# Building the dev branch on macOS

The fork uses the official SDLPal submodule revisions. For a fresh clone, run
these commands at the repository root to resolve the relative URLs against
the upstream organization.

```sh
for module in 3rd/SDL 3rd/googletest 3rd/mingw-std-threads scripts; do
    git config "submodule.$module.url" "https://github.com/sdlpal/${module##*/}.git"
done
git submodule update --init
```

## iOS

The local Xcode 27 build uses iOS 15 or later. SDL's Xcode project reads an
optional local configuration. The example sets its iOS deployment target and
uses SDL's embedded shaders on machines without the Metal compiler. If you
already have a local configuration, merge the settings manually.

```sh
cp -n ios/SDLPal/SDL-build.xcconfig.example 3rd/SDL/Xcode/SDL/build.xcconfig
cd ios/SDLPal
pod install
open SDLPal.xcworkspace
```

Choose your signing team and a bundle identifier you own before installing
on a device. The SDL configuration stays local to the submodule. It can
appear as an untracked file there.

## macOS

Open `macos/Pal.xcodeproj` and choose the SDLPal scheme. To reproduce the
Release build on a Mac without the Metal compiler, run from the repository root.

```sh
xcodebuild -project macos/Pal.xcodeproj -scheme SDLPal -configuration Release \
    -destination 'platform=macOS' -derivedDataPath "$PWD/build/dev/mac" \
    'EXCLUDED_SOURCE_FILE_NAMES=*.metal' MACOSX_DEPLOYMENT_TARGET=12.0 CODE_SIGN_IDENTITY=- build
```

Supply your own game data. The repository does not include local saves,
developer certificates, or provisioning profiles.
