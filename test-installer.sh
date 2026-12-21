#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
wd=$(mktemp -d)
cc -DSC_INSTALL_HOST -DSC_EXTERNAL_PACKAGE -DINSTALL_BASE="\"$wd/homebrew\"" -DINSTALL_DATA="\"$wd\"" -Iservice/src service/src/savecloud_installer.c service/src/savecloud_bootstrap.c service/tests/installer_http_stub.c -lminizip -lz -o "$wd/test"
"$wd/test" && exit 1 || test $? -eq 3
cp local/dist/PS5-SaveCloud-App.zip "$wd/"
for flag in SC_TEST_NO_MANAGER SC_TEST_BAD_CONFIG; do
    env "$flag=1" "$wd/test" && exit 1 || test $? -eq 6
    test ! -e "$wd/homebrew"
    test ! -e "$wd/ps5-savecloud.elf"
done
"$wd/test"
cmp local/service/build/ps5-savecloud.elf "$wd/ps5-savecloud.elf"
cmp local/app/dist/PPSA99370/eboot.bin "$wd/homebrew/PPSA99370/eboot.bin"
"$wd/test" && exit 1 || test $? -eq 1
echo "PASS: missing package, unavailable Manager, malformed configuration, installation and duplicate protection"
