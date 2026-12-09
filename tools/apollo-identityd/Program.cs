using HIDMaestro;
using System.Diagnostics;
using System.IO.Pipes;
using System.Security.AccessControl;
using System.Security.Principal;

namespace ApolloIdentityd;

/// <summary>
/// Apollo identity sidecar: one HIDMaestro USB/IP controller per pipe client.
/// </summary>
internal static class Program
{
    private static readonly object ContextLock = new();
    private static HMContext? _context;

    private static int Main(string[] args)
    {
        using var mutex = new Mutex(true, @"Global\ApolloIdentityd", out var createdNew);
        if (!createdNew)
        {
            Log.Write("another instance is already running");
            return 0;
        }

        StartParentMonitor(args);

        Log.Write($"starting pid={Environment.ProcessId} elevated={IsElevated()}");
        try
        {
            HMContext.InstallUsbipBackend(message => Log.Write("usbip: " + message));
            _context = new HMContext(HMBackend.Usbip);
            var loaded = _context.LoadDefaultProfiles();
            Log.Write($"profiles loaded={loaded}");
        }
        catch (Exception ex)
        {
            Log.Write("initialization failed: " + ex);
            return 1;
        }

        while (true)
        {
            NamedPipeServerStream? pipe = null;
            try
            {
                pipe = CreatePipeServer();
                pipe.WaitForConnection();
                var client = pipe;
                pipe = null;
                _ = Task.Run(() => HandleClient(client));
            }
            catch (Exception ex)
            {
                Log.Write("pipe accept failed: " + ex.Message);
                pipe?.Dispose();
                Thread.Sleep(1000);
            }
        }
    }

    private static NamedPipeServerStream CreatePipeServer()
    {
        var security = new PipeSecurity();
        security.AddAccessRule(new PipeAccessRule(
            new SecurityIdentifier(WellKnownSidType.LocalSystemSid, null),
            PipeAccessRights.FullControl,
            AccessControlType.Allow));
        security.AddAccessRule(new PipeAccessRule(
            new SecurityIdentifier(WellKnownSidType.BuiltinAdministratorsSid, null),
            PipeAccessRights.FullControl,
            AccessControlType.Allow));

        using var identity = WindowsIdentity.GetCurrent();
        if (identity.User is { } user)
        {
            security.AddAccessRule(new PipeAccessRule(
                user,
                PipeAccessRights.FullControl,
                AccessControlType.Allow));
        }

        return NamedPipeServerStreamAcl.Create(
            Protocol.PipeName,
            PipeDirection.InOut,
            4,
            PipeTransmissionMode.Byte,
            PipeOptions.None,
            0,
            0,
            security);
    }

    private static void HandleClient(NamedPipeServerStream pipe)
    {
        PadSession? session = null;
        try
        {
            if (!Protocol.ReadFrame(pipe, out var type, out var payload) || type != MessageType.Hello)
            {
                Log.Write("client did not send hello");
                return;
            }

            var version = Protocol.ReadHello(payload);
            if (version != Protocol.Version)
            {
                Log.Write($"client protocol {version} != {Protocol.Version}");
                Protocol.WriteFrame(pipe, MessageType.Error,
                                    Protocol.EncodeError(1, "protocol version mismatch"));
                return;
            }
            Protocol.WriteHelloAck(pipe);

            if (!Protocol.ReadFrame(pipe, out type, out payload) || type != MessageType.Create)
            {
                Log.Write("client did not send create");
                return;
            }

            var (form, profileId, identityKey) = Protocol.DecodeCreate(payload);
            var result = CreatePad(profileId, identityKey, form, pipe, out session);
            Protocol.WriteFrame(pipe, MessageType.CreateResult,
                                Protocol.EncodeCreateResult(result.Status,
                                                            result.VendorId,
                                                            result.ProductId,
                                                            result.Profile,
                                                            result.Message));

            if (session is null)
            {
                return;
            }

            // Output callbacks can fire while CreatePad is opening the GIP
            // device. Start pipe writes only after CreateResult is on the wire
            // so feedback cannot overtake the response the client is waiting for.
            session.StartFeedbackWriter();
            Log.Write($"pad created profile={result.Profile} vid={result.VendorId:X4} pid={result.ProductId:X4}");
            while (Protocol.ReadFrame(pipe, out type, out payload))
            {
                switch (type)
                {
                    case MessageType.State:
                        session.Submit(payload);
                        break;
                    case MessageType.Destroy:
                        Log.Write("client requested destroy");
                        return;
                    case MessageType.Hello:
                        break;
                    default:
                        Log.Write($"unexpected message {type}");
                        break;
                }
            }
            Log.Write("client disconnected");
        }
        catch (Exception ex)
        {
            Log.Write("client failed: " + ex.Message);
        }
        finally
        {
            session?.Dispose();
            try
            {
                pipe.Dispose();
            }
            catch
            {
                // Already closed.
            }
        }
    }

    private static (int Status,
                    ushort VendorId,
                    ushort ProductId,
                    string Profile,
                    string Message)
        CreatePad(string profileId,
                  string identityKey,
                  byte form,
                  NamedPipeServerStream pipe,
                  out PadSession? session)
    {
        session = null;
        var context = _context;
        if (context is null)
        {
            return (-1, 0, 0, profileId, "sidecar is not initialized");
        }

        if (string.IsNullOrWhiteSpace(profileId))
        {
            profileId = "xbox-series-xs";
        }

        // Phase 1 exposes only Xbox gamepad profiles. Keyboards, mice, touch,
        // wheels and flight sticks stay out of the remote identity plane.
        if (!profileId.StartsWith("xbox-", StringComparison.OrdinalIgnoreCase))
        {
            return (-1, 0, 0, profileId, "profile is not allowed");
        }

        var profile = context.GetProfile(profileId);
        if (profile is null)
        {
            return (-1, 0, 0, profileId, "profile not found");
        }
        if (!string.Equals(profile.Type, "gamepad", StringComparison.OrdinalIgnoreCase))
        {
            return (-1, 0, 0, profileId, "profile is not a gamepad");
        }
        if (string.IsNullOrWhiteSpace(identityKey))
        {
            identityKey = "apollo/" + Guid.NewGuid().ToString("N");
        }
        if (identityKey.Length > 200)
        {
            identityKey = identityKey[..200];
        }

        try
        {
            HMController pad;
            lock (ContextLock)
            {
                pad = context.CreateController(profile, identityKey, HMBackend.Usbip);
            }
            session = new PadSession(pad, profile, pipe);
            Log.Write($"create profile={profile.Id} form={form} key={identityKey}");
            return (0, profile.VendorId, profile.ProductId, profile.Id, string.Empty);
        }
        catch (Exception ex)
        {
            Log.Write($"create failed profile={profileId}: {ex}");
            return (-1, 0, 0, profileId, ex.Message);
        }
    }

    private static void StartParentMonitor(string[] args)
    {
        var index = Array.IndexOf(args, "--parent");
        if (index < 0 || index + 1 >= args.Length || !int.TryParse(args[index + 1], out var pid))
        {
            return;
        }

        var thread = new Thread(() =>
        {
            try
            {
                Process.GetProcessById(pid).WaitForExit();
            }
            catch
            {
                // Parent already gone.
            }
            Log.Write($"parent {pid} exited; stopping");
            Environment.Exit(0);
        })
        {
            IsBackground = true,
            Name = "apollo-parent-monitor",
        };
        thread.Start();
    }

    private static bool IsElevated()
    {
        using var identity = System.Security.Principal.WindowsIdentity.GetCurrent();
        var principal = new System.Security.Principal.WindowsPrincipal(identity);
        return principal.IsInRole(System.Security.Principal.WindowsBuiltInRole.Administrator);
    }
}
