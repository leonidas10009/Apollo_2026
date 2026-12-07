@echo off
setlocal
pushd "%~dp0"

set "ALLOW_DEV_CERT=0"
if /I "%~1"=="--allow-dev-cert" set "ALLOW_DEV_CERT=1"

set "CERTUTIL=certutil"
where certutil >nul 2>&1 || set "CERTUTIL=%SystemRoot%\System32\certutil.exe"

if not exist "nefconc.exe" (
    echo ERROR: nefconc.exe was not found in %~dp0
    goto :fail
)
if not exist "apollohid.inf" (
    echo ERROR: apollohid.inf was not found in %~dp0
    goto :fail
)
if not exist "apollohid_umdf.dll" (
    echo ERROR: apollohid_umdf.dll was not found in %~dp0
    goto :fail
)
if not exist "apollo_xusb360.dll" (
    echo ERROR: apollo_xusb360.dll was not found in %~dp0
    goto :fail
)
if not exist "apollohid.cat" (
    echo ERROR: apollohid.cat was not found in %~dp0
    goto :fail
)

echo ================
if exist "apollohid-dev.cer" (
    if "%ALLOW_DEV_CERT%"=="0" (
        echo ERROR: This bundle contains a self-signed development certificate.
        echo        Trusting it requires explicit opt-in. Re-run with --allow-dev-cert
        echo        for a controlled test machine, or use an OV/SignPath-signed package.
        goto :fail
    )
    echo Installing the Apollo HID development certificate...
    %CERTUTIL% -addstore -f root "apollohid-dev.cer"
    if errorlevel 1 goto :fail
    %CERTUTIL% -addstore -f TrustedPublisher "apollohid-dev.cer"
    if errorlevel 1 goto :fail
) else (
    echo No development certificate bundled; assuming a public/OV-signed package.
)

echo ================
echo Removing the previous Apollo HID devices...

nefconc.exe --remove-device-node --hardware-id root\apollo_xusb360 --class-guid "4D36E97D-E325-11CE-BFC1-08002BE10318"
nefconc.exe --remove-device-node --hardware-id root\apollo_hid --class-guid "4D36E97D-E325-11CE-BFC1-08002BE10318"

echo ================
echo Creating the Apollo HID device node...

nefconc.exe --create-device-node --class-name System --class-guid "4D36E97D-E325-11CE-BFC1-08002BE10318" --hardware-id root\apollo_hid --no-duplicates
if errorlevel 1 goto :fail

echo ================
echo Installing the Apollo HID driver...

nefconc.exe --install-driver --inf-path "apollohid.inf"
if errorlevel 1 goto :fail

echo ================
echo Done!
set "EXIT_CODE=0"
goto :finish

:fail
echo ERROR: Apollo HID driver installation failed.
set "EXIT_CODE=1"

:finish
popd
endlocal & exit /b %EXIT_CODE%
