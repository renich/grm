Name:           grm
Version:        0.11.0
Release:        %autorelease
Summary:        Fast native Telegram CLI client powered by TDLib and C++23

License:        GPL-3.0-or-later AND GFDL-1.3-or-later
URL:            https://gitlab.com/renich/%{name}
Source0:        %{url}/-/archive/v%{version}/%{name}-v%{version}.tar.gz

BuildRequires:  clang >= 18
BuildRequires:  cmake >= 3.25
BuildRequires:  ninja-build
BuildRequires:  python3-docutils
BuildRequires:  pkgconfig(json-c)
BuildRequires:  pkgconfig(openssl)
BuildRequires:  pkgconfig(tdjson)
BuildRequires:  pkgconfig(zlib)

%description
High-performance, type-safe Telegram command-line client written in C++23
and powered by TDLib. Supports full CRUD operations across chats, messages,
forum topics, media uploads/downloads, folders, stories, and emoji statuses.

%prep
%autosetup -n %{name}-v%{version} -p1

%build
%cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++ -DGRM_EMBED_USER_RPATH=OFF -DCMAKE_SKIP_RPATH=ON
%cmake_build
rst2man docs/man/grm.1.rst %{name}.1
sed -i 's/\.SH Name/\.SH NAME/' %{name}.1
sed -i 's/\.SH Author/\.SH Authors/' %{name}.1

%install
%cmake_install
install -Dpm 0644 %{name}.1 %{buildroot}%{_mandir}/man1/%{name}.1
install -Dpm 0644 completions/grm.bash %{buildroot}%{_datadir}/bash-completion/completions/%{name}
install -Dpm 0644 completions/_grm %{buildroot}%{_datadir}/zsh/site-functions/_%{name}
install -Dpm 0644 completions/grm.fish %{buildroot}%{_datadir}/fish/vendor_completions.d/%{name}.fish

%check
%ctest

%files
%license LICENSE LICENSE-DOCS
%doc README.rst CHANGELOG.rst
%{_bindir}/%{name}
%{_mandir}/man1/%{name}.1*
%{_datadir}/bash-completion/completions/%{name}
%{_datadir}/zsh/site-functions/_%{name}
%{_datadir}/fish/vendor_completions.d/%{name}.fish

%changelog
%autochangelog
