using HIDMaestro;
using System.Globalization;
using System.Threading.Channels;

namespace ApolloIdentityd;

/// <summary>
/// One controller: owns the HIDMaestro pad and translates Apollo state/feedback.
/// </summary>
internal sealed class PadSession : IDisposable
{
    private const uint ButtonA = 1u << 0;
    private const uint ButtonB = 1u << 1;
    private const uint ButtonX = 1u << 2;
    private const uint ButtonY = 1u << 3;
    private const uint DpadUp = 1u << 4;
    private const uint DpadDown = 1u << 5;
    private const uint DpadLeft = 1u << 6;
    private const uint DpadRight = 1u << 7;
    private const uint ButtonStart = 1u << 8;
    private const uint ButtonBack = 1u << 9;
    private const uint ButtonGuide = 1u << 10;
    private const uint ButtonLeftThumb = 1u << 11;
    private const uint ButtonRightThumb = 1u << 12;
    private const uint ButtonLeftShoulder = 1u << 13;
    private const uint ButtonRightShoulder = 1u << 14;
    private const uint ButtonTouchpad = 1u << 15;
    private const uint ButtonTouchpadClick = 1u << 16;
    private const uint ButtonShare = 1u << 17;
    private const uint ButtonOptions = 1u << 18;
    private const uint ButtonPaddle1 = 1u << 19;
    private const uint ButtonPaddle2 = 1u << 20;
    private const uint ButtonPaddle3 = 1u << 21;
    private const uint ButtonPaddle4 = 1u << 22;

    private readonly HMController _pad;
    private readonly HMProfile _profile;
    private readonly Stream _stream;
    private readonly object _stateLock = new();
    private readonly Channel<byte[]> _feedbackQueue = Channel.CreateBounded<byte[]>(
        new BoundedChannelOptions(32)
        {
            FullMode = BoundedChannelFullMode.DropOldest,
            SingleReader = true,
            SingleWriter = false,
        });
    private readonly CancellationTokenSource _feedbackCancellation = new();
    private readonly Dictionary<HMAxis, float> _axes = new();
    private Task? _feedbackWriter;
    private int _feedbackStarted;
    private int _disposed;
    private int _loggedFields;

    public PadSession(HMController pad, HMProfile profile, Stream stream)
    {
        _pad = pad;
        _profile = profile;
        _stream = stream;

        foreach (var stick in profile.Sticks)
        {
            _axes[stick.XAxis] = 0.5f;
            if (stick.YAxis != HMAxis.None)
            {
                _axes[stick.YAxis] = 0.5f;
            }
        }
        foreach (var trigger in profile.Triggers)
        {
            _axes[trigger.Axis] = 0.0f;
        }

        _pad.OutputDecoded += OnOutputDecoded;
    }

    public HMController Controller => _pad;

    /// <summary>
    /// Start forwarding feedback after the CreateResult frame has been sent.
    /// Events that arrive during device creation remain queued until this call.
    /// </summary>
    public void StartFeedbackWriter()
    {
        if (Interlocked.CompareExchange(ref _feedbackStarted, 1, 0) != 0)
        {
            return;
        }
        _feedbackWriter = Task.Run(FeedbackWriterLoopAsync);
    }

    public void Submit(byte[] payload)
    {
        var (buttons, leftTrigger, rightTrigger, leftX, leftY, rightX, rightY) =
            Protocol.DecodeState(payload);

        lock (_stateLock)
        {
            // HIDMaestro's simple stick list is ordered left, right, third,
            // fourth; it does not fill RoleX/RoleY for the GIP profile. Map by
            // position so the left stick does not silently use the right
            // stick's values.
            for (var index = 0; index < _profile.Sticks.Count; ++index)
            {
                var stick = _profile.Sticks[index];
                var left = index == 0;
                _axes[stick.XAxis] = NormalizeStick(left ? leftX : rightX);
                if (stick.YAxis != HMAxis.None)
                {
                    _axes[stick.YAxis] = NormalizeStick(left ? leftY : rightY);
                }
            }

            foreach (var trigger in _profile.Triggers)
            {
                var left = trigger.Role == HMAxisRole.LeftTrigger;
                _axes[trigger.Axis] = NormalizeTrigger(left ? leftTrigger : rightTrigger);
            }

            _pad.SubmitState(new HMGamepadState
            {
                Buttons = MapButtons(buttons),
                Hat = MapHat(buttons),
                Axes = _axes,
            });
        }
    }

    private void OnOutputDecoded(object? sender, HMOutputDecodedEventArgs e)
    {
        try
        {
            var fields = e.Fields;
            if (Interlocked.Exchange(ref _loggedFields, 1) == 0)
            {
                Log.Write("output fields: " + string.Join(", ", fields.Keys));
            }

            var low = Field(fields, "leftMotor", "lowFrequency", "low_frequency");
            var high = Field(fields, "rightMotor", "highFrequency", "high_frequency");
            var leftTrigger = Field(fields, "leftTriggerMotor", "leftTriggerRumble", "left_trigger");
            var rightTrigger = Field(fields, "rightTriggerMotor", "rightTriggerRumble", "right_trigger");
            var red = Field(fields, "red", "ledRed", "led_red");
            var green = Field(fields, "green", "ledGreen", "led_green");
            var blue = Field(fields, "blue", "ledBlue", "led_blue");

            // Test for field presence, not nonzero values: zero-valued reports
            // are the stop-rumble command and must reach the remote controller.
            if (HasAnyField(fields,
                            "leftMotor", "lowFrequency", "low_frequency",
                            "rightMotor", "highFrequency", "high_frequency",
                            "leftTriggerMotor", "leftTriggerRumble", "left_trigger",
                            "rightTriggerMotor", "rightTriggerRumble", "right_trigger"))
            {
                QueueFeedback(Protocol.EncodeFeedback(0,
                                                      ToWord(low),
                                                      ToWord(high),
                                                      ToWord(leftTrigger),
                                                      ToWord(rightTrigger),
                                                      0,
                                                      0,
                                                      0));
            }

            // Zero RGB is also meaningful: games use it to switch the light off.
            if (HasAnyField(fields,
                            "red", "ledRed", "led_red",
                            "green", "ledGreen", "led_green",
                            "blue", "ledBlue", "led_blue"))
            {
                QueueFeedback(Protocol.EncodeFeedback(1,
                                                      0,
                                                      0,
                                                      0,
                                                      0,
                                                      ToByte(red),
                                                      ToByte(green),
                                                      ToByte(blue)));
            }
        }
        catch (Exception ex)
        {
            Log.Write("output decode failed: " + ex);
        }
    }

    private static bool HasAnyField(IReadOnlyDictionary<string, object> fields,
                                    params string[] names)
    {
        foreach (var name in names)
        {
            if (fields.ContainsKey(name))
            {
                return true;
            }
        }
        return false;
    }

    private void QueueFeedback(byte[] payload)
    {
        if (Volatile.Read(ref _disposed) == 0 && !_feedbackQueue.Writer.TryWrite(payload))
        {
            Log.Write("feedback dropped because its queue is closed");
        }
    }

    private async Task FeedbackWriterLoopAsync()
    {
        try
        {
            await foreach (var payload in _feedbackQueue.Reader
                               .ReadAllAsync(_feedbackCancellation.Token)
                               .ConfigureAwait(false))
            {
                await Protocol.WriteFrameAsync(_stream,
                                               MessageType.Feedback,
                                               payload,
                                               _feedbackCancellation.Token)
                             .ConfigureAwait(false);
            }
        }
        catch (OperationCanceledException) when (_feedbackCancellation.IsCancellationRequested)
        {
            // Normal controller teardown.
        }
        catch (Exception ex)
        {
            Log.Write("feedback pipe failed: " + ex.Message);
        }
    }

    public void Dispose()
    {
        if (Interlocked.Exchange(ref _disposed, 1) != 0)
        {
            return;
        }

        _pad.OutputDecoded -= OnOutputDecoded;
        _feedbackQueue.Writer.TryComplete();
        _feedbackCancellation.Cancel();

        // Cancellation should unblock the asynchronous pipe write. Bound the
        // wait so a broken client cannot hold controller cleanup indefinitely.
        try
        {
            _feedbackWriter?.Wait(TimeSpan.FromSeconds(1));
        }
        catch (AggregateException ex)
        {
            Log.Write("feedback writer stopped: " + ex.GetBaseException().Message);
        }

        _pad.Dispose();
        if (_feedbackWriter is null || _feedbackWriter.IsCompleted)
        {
            _feedbackCancellation.Dispose();
        }
    }

    private static HMButton MapButtons(uint mask)
    {
        var result = HMButton.None;
        if ((mask & ButtonA) != 0) result |= HMButton.A;
        if ((mask & ButtonB) != 0) result |= HMButton.B;
        if ((mask & ButtonX) != 0) result |= HMButton.X;
        if ((mask & ButtonY) != 0) result |= HMButton.Y;
        if ((mask & ButtonStart) != 0) result |= HMButton.Start;
        if ((mask & ButtonBack) != 0) result |= HMButton.Back;
        if ((mask & ButtonGuide) != 0) result |= HMButton.Guide;
        if ((mask & ButtonLeftThumb) != 0) result |= HMButton.LeftStick;
        if ((mask & ButtonRightThumb) != 0) result |= HMButton.RightStick;
        if ((mask & ButtonLeftShoulder) != 0) result |= HMButton.LeftBumper;
        if ((mask & ButtonRightShoulder) != 0) result |= HMButton.RightBumper;
        if ((mask & (ButtonTouchpad | ButtonTouchpadClick)) != 0) result |= HMButton.Touchpad;
        if ((mask & ButtonShare) != 0) result |= HMButton.Share;
        if ((mask & ButtonOptions) != 0) result |= HMButton.Start;
        if ((mask & ButtonPaddle1) != 0) result |= HMButton.LeftPaddle;
        if ((mask & ButtonPaddle2) != 0) result |= HMButton.RightPaddle;
        if ((mask & ButtonPaddle3) != 0) result |= HMButton.LeftPaddle2;
        if ((mask & ButtonPaddle4) != 0) result |= HMButton.RightPaddle2;
        return result;
    }

    private static HMHat MapHat(uint mask)
    {
        var up = (mask & DpadUp) != 0;
        var down = (mask & DpadDown) != 0;
        var left = (mask & DpadLeft) != 0;
        var right = (mask & DpadRight) != 0;

        if (up && right) return HMHat.NorthEast;
        if (down && right) return HMHat.SouthEast;
        if (down && left) return HMHat.SouthWest;
        if (up && left) return HMHat.NorthWest;
        if (up) return HMHat.North;
        if (down) return HMHat.South;
        if (left) return HMHat.West;
        if (right) return HMHat.East;
        return HMHat.None;
    }

    private static float NormalizeStick(short value)
    {
        return (value + 32768f) / 65535f;
    }

    private static float NormalizeTrigger(byte value)
    {
        return value / 255f;
    }

    private static int Field(IReadOnlyDictionary<string, object> fields, params string[] names)
    {
        foreach (var name in names)
        {
            foreach (var pair in fields)
            {
                if (!string.Equals(pair.Key, name, StringComparison.OrdinalIgnoreCase))
                {
                    continue;
                }

                return pair.Value switch
                {
                    byte b => b,
                    sbyte sb => sb,
                    short s => s,
                    ushort us => us,
                    int i => i,
                    uint ui => (int) ui,
                    float f => (int) MathF.Round(f),
                    double d => (int) Math.Round(d),
                    _ => int.TryParse(Convert.ToString(pair.Value, CultureInfo.InvariantCulture),
                                      NumberStyles.Integer,
                                      CultureInfo.InvariantCulture,
                                      out var parsed)
                        ? parsed
                        : 0,
                };
            }
        }
        return 0;
    }

    private static ushort ToWord(int value)
    {
        if (value <= 0) return 0;
        if (value >= 65535) return 65535;
        return (ushort) value;
    }

    private static byte ToByte(int value)
    {
        if (value <= 0) return 0;
        if (value >= 255) return 255;
        return (byte) value;
    }
}
