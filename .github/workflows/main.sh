#!/usr/bin/env bash

function f_setup
{
    if [[ -f '/etc/os-release' ]]; then
        source '/etc/os-release'
        case ${ID:?} in
            msys2) return 0 ;;
            debian | ubuntu) sudo bash -c '
                apt-get update
                apt-get install -y clang-{tidy,format} shfmt {cpp,shell}check meson auto{conf,make} {lib,its}tool gettext cmake {y,n}asm gperf python3 perl ninja-build pkgconf g++-mingw-w64-x86-64 libgomp1 gcc nsis bison flex make
            ' ;;
            fedora | alma) sudo dnf install -y shfmt {cpp,shell}check meson auto{conf,make} libtool gettext cmake {y,n}asm gperf python{,3-pip} perl ninja-build pkgconf mingw64-{libgomp,gcc,gcc-c++,nsis} bison flex make gcc-c++ ;;
        esac 1>/dev/null
        shellcheck --external-sources "${0}" #~ packages/*/*.sh
        shfmt -ci -fn -i 4 -d "${0}"         #~ packages/*/*.sh
        #~ clang-tidy --warnings-as-errors=* ewpi*.{c,h}
        #~ clang-format --dry-run --Werror -style=Mozilla ewpi*.{c,h}
    fi
}

set -xeuo pipefail

f_setup

if [[ "${MSYSTEM:-}" == CLANG64 ]]; then
    tool_dir="$(dirname "$(command -v x86_64-w64-mingw32-gcc)")"
    for tool in ar dlltool nm ranlib strip windres ld; do
        cp "$(command -v "${tool}")" "${tool_dir}/x86_64-w64-mingw32-${tool}.exe"
    done
fi

while read -r; do
    command -V "${REPLY}"
done < <(printf '%s\n' \
    x86_64-w64-mingw32-gcc x86_64-w64-mingw32-g++ x86_64-w64-mingw32-ar \
    x86_64-w64-mingw32-dlltool x86_64-w64-mingw32-nm x86_64-w64-mingw32-ranlib \
    x86_64-w64-mingw32-strip x86_64-w64-mingw32-windres x86_64-w64-mingw32-ld \
    meson make python perl ninja nasm yasm gperf wget bison flex itstool makensis \
    git tar patch autoreconf pkg-config)

gcc -W{all,extra,pedantic,shadow,conversion} -O2 -o ewpi{,*.c}

if [[ -n "${MSYSTEM:-}" ]]; then
    PATH="$(cygpath -pw "$PATH")" ./ewpi --verbose --host=x86_64-w64-mingw32
else
    ./ewpi --verbose --host=x86_64-w64-mingw32
fi
