# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
#
# The RPM of OpenRMH-IRCAM (handover Phase 8). Built by packaging/linux/build-rpm.sh (and the CI), or by COPR from the
# source RPM. The source tarball is GitHub's archive of the tag v%%{version} (build-rpm.sh makes the same one with
# `git archive --prefix=OpenRMH-IRCAM-%%{version}/`).

Name:           openrmh-ircam
Version:        4.0.0
Release:        1%{?dist}
Summary:        Live view, measurements and recording for USB thermal cameras

License:        MIT
URL:            https://github.com/junt506/OpenRMH-IRCAM
Source0:        %{url}/archive/v%{version}/%{name}-%{version}.tar.gz

BuildRequires:  cmake
BuildRequires:  ninja-build
BuildRequires:  gcc-c++
BuildRequires:  pkgconfig(Qt6Quick)
BuildRequires:  pkgconfig(Qt6QuickControls2)
BuildRequires:  pkgconfig(Qt6OpenGLWidgets)
BuildRequires:  pkgconfig(Qt6Svg)
BuildRequires:  pkgconfig(libusb-1.0)
BuildRequires:  desktop-file-utils
BuildRequires:  libappstream-glib
BuildRequires:  systemd-rpm-macros

# QML modules and the SVG image plugin are loaded at run time, so they are not found by the library scan.
Requires:       qt6-qtdeclarative%{?_isa}
Requires:       qt6-qtsvg%{?_isa}
Requires:       hicolor-icon-theme
# pw-play, for the alarm's sound
Recommends:     pipewire-utils
# Owns %%{_udevrulesdir}, and its file trigger reloads the rules.
Requires:       systemd-udev

# Bundled header-only / single-file libraries (third_party/): stb_image + stb_image_write, nlohmann/json.
Provides:       bundled(stb_image)
Provides:       bundled(stb_image_write)
Provides:       bundled(nlohmann-json) = 3.12.0

%description
OpenRMH-IRCAM is a cross-platform port of Rune Mark Hansen's IRCAM Thermal
Viewer for USB thermal cameras such as the Thermal Master P2: the live thermal
image with color palettes and a temperature scale, spot, line and area
measurements, tracking of warm targets, a 3D surface view, and raw recording
and playback. A udev rule gives the logged-in user access to the supported
cameras.

%prep
%autosetup -p1 -n OpenRMH-IRCAM-%{version}
cp -p third_party/stb/LICENSE LICENSE.stb
cp -p third_party/nlohmann/LICENSE.MIT LICENSE.nlohmann-json

%build
%cmake -G Ninja \
    -DCMAKE_REQUIRE_FIND_PACKAGE_Qt6=ON \
    -DIRCAM_BUILD_TESTS=OFF \
    -DIRCAM_BUILD_TOOLS=OFF \
    -DIRCAM_WERROR=OFF
%cmake_build --target ircam-viewfinder

%install
install -D -m 0755 %{__cmake_builddir}/app/quick/ircam-viewfinder %{buildroot}%{_bindir}/openrmh-ircam
sed -e 's|@EXEC@|openrmh-ircam|' -e 's|@ICON@|openrmh-ircam|' packaging/linux/openrmh-ircam.desktop.in > openrmh-ircam.desktop
desktop-file-install --dir=%{buildroot}%{_datadir}/applications openrmh-ircam.desktop
install -D -m 0644 packaging/linux/openrmh-ircam.png %{buildroot}%{_datadir}/icons/hicolor/256x256/apps/openrmh-ircam.png
install -D -m 0644 packaging/linux/70-openrmh-ircam.rules %{buildroot}%{_udevrulesdir}/70-openrmh-ircam.rules
install -D -m 0644 packaging/linux/io.github.junt506.openrmh_ircam.metainfo.xml \
    %{buildroot}%{_metainfodir}/io.github.junt506.openrmh_ircam.metainfo.xml

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/openrmh-ircam.desktop
appstream-util validate-relax --nonet %{buildroot}%{_metainfodir}/io.github.junt506.openrmh_ircam.metainfo.xml

# The udev rule needs no scriptlet: systemd-udev's file trigger reloads the rules when a package installs one.

%files
%license LICENSE NOTICE.md LICENSE.stb LICENSE.nlohmann-json
%doc README.md docs/LINUX.md
%{_bindir}/openrmh-ircam
%{_datadir}/applications/openrmh-ircam.desktop
%{_datadir}/icons/hicolor/256x256/apps/openrmh-ircam.png
%{_udevrulesdir}/70-openrmh-ircam.rules
%{_metainfodir}/io.github.junt506.openrmh_ircam.metainfo.xml

%changelog
* Tue Dec 15 2026 qewave and contributors - 4.0.0-1
- First RPM of the Fedora port.
