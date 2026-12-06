@echo off
setlocal
pushd "%~dp0"

if not exist "nefconc.exe" (
    echo ERROR: nefconc.exe was not found in %~dp0
    goto :fail
)

echo ================
echo Removing the Apollo HID devices...

nefconc.exe --remove-device-node --hardware-id root\apollo_xusb360 --class-guid "4D36E97D-E325-11CE-BFC1-08002BE10318"
nefconc.exe --remove-device-node --hardware-id root\apollo_hid --class-guid "4D36E97D-E325-11CE-BFC1-08002BE10318"

echo ================
echo Removing the Apollo HID driver package...

nefconc.exe --remove-driver-store-package --inf-name "apollohid.inf" --class-guid "4D36E97D-E325-11CE-BFC1-08002BE10318"
if errorlevel 1 (
    echo WARN: the Apollo HID driver package was not found or could not be removed.
)

echo ================
echo Done!
set "EXIT_CODE=0"
goto :finish

:fail
echo ERROR: Apollo HID driver uninstallation failed.
set "EXIT_CODE=1"

:finish
popd
endlocal & exit /b %EXIT_CODE%
