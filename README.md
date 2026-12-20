# CIC xDrive Diagnosis

Monitor the DSC and transfer case from the native BMW CIC **Vehicle Information** menu. The plugin uses the CIC MOIP service for diagnostics and the [CIC Plugin Framework](https://github.com/josemalm32/cic-plugin-framework) for the iDrive interface and background updates.

## Using the plugin

Open **Vehicle Information > xDrive Diagnosis** and select **Leer ahora y repetir cada minuto**. The first scan starts immediately. The next scan starts 60 seconds after the previous one finishes.

- Select **Detener seguimiento** to stop monitoring for this session.
- Check **Leer al arrancar y cada minuto** to start monitoring whenever the plugin loads. CFW keeps this preference across updates.

The page shows the DSC and transfer case identifiers, the latest diagnostic status and the number of DSC fault codes. On VGSG70 and VGSG90, the two labels after the hexadecimal byte describe clutch status and fault status. On supported UDS controllers, the page shows the LMV activation flag.

The three HMI rows show the latest raw speed, parking brake and speed lock samples. Use the CFW log export to inspect diagnostic responses, individual fault codes and the first three samples of each HMI signal.

## Build and install

Use Windows with Python 3, MinGW GCC with pthreads and QNX Momentics 6.3 for SH4. Clone all three repositories into the same parent directory.

```powershell
git clone https://github.com/josemalm32/cic-plugin-framework.git
git clone https://github.com/josemalm32/cic-bmw-diagnostics.git
git clone https://github.com/josemalm32/cic-xdrive.git
cd cic-xdrive
python test.py
python build.py
```

The build uses QNX_HOST and QNX_TARGET or the default toolchain under C:/QNX630. Extract out/xdrive-diagnosis-0.4.0.zip into the plugins directory on the CFW USB drive. Confirm that plugins/cic-xdrive/plugin.ini exists, then install the plugin from **Settings > CFW**.

## Source

The native module and background worker live in module.c. The diagnostic queries and response decoders live in scan.h. The build links the MOIP transport and protocol helpers from [BMW Diagnostics](https://github.com/josemalm32/cic-bmw-diagnostics). The desktop tests exercise the diagnostic parser, HMI events, saved preferences and a separate simulator.
