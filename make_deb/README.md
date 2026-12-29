# Debian package

The package installs the program to `/usr/lib/phirap`, the command `phirap` and the menu entry.
TDLib is inside, everything else comes from the system.

## Build

NAppGUI, TDLib and Go must be installed (task 8 of `./ask.sh`), and `telegram-app.json` filled in.

```
cd src
dpkg-buildpackage -us -uc -b
```

## Install

```
sudo apt install ./phirap_0.1.0-1_amd64.deb
```

## Show the installed files

```
dpkg -L phirap
```

## Remove

```
sudo apt remove phirap
```
