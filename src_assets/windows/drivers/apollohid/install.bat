@echo off
setlocal
pushd "%~dp0"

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
if not exist "apollohid-dev.cer" (
    echo ERROR: apollohid-dev.cer was not found in %~dp0
    goto :fail
)

echo ================
echo Installing the Apollo HID certificate...

%CERTUTIL% -addstore -f root "apollohid-dev.cer"
if errorlevel 1 goto :fail
%CERTUTIL% -addstore -f TrustedPublisher "apollohid-dev.cer"
if errorlevel 1 goto :fail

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
