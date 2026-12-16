#!/bin/bash
# Builds app/src/main/assets/ports/pop-<game>-controls.dex: the two classes of Cleverdee's Prince of Persia ports (MIT,
# https://github.com/Cleverdee/pop-sot-android, pop-ww-android and pop-t2t-android) that controls.patch changes. PortHub
# puts it in front of the author's own classes when it fixes the APK on the device.
# Usage: build.sh sot|ww|t2t <checkout of the port at the tag in recipes.json> [false]
# "false" leaves the menus alone, for a game whose menus read the controller. Needs JAVA_HOME and ANDROID_HOME.
set -e
game=$1
src=$(cd "$2" && pwd)
menus=${3:-true}
here=$(cd "$(dirname "$0")" && pwd)
out=$here/../../app/src/main/assets/ports
work=$here/build
tools=$(ls -d "$ANDROID_HOME"/build-tools/* | tail -1)
jar=$ANDROID_HOME/platforms/android-36/android.jar
rm -rf "$work"
mkdir -p "$work/classes" "$out"
cp -r "$src/android/app/src/main/java/com" "$work/"
sed -i 's/\r$//' "$work"/com/cleverdee/pop3/*.java
(cd "$work/com/cleverdee/pop3" && patch -p1 < "$here/controls.patch")
sed -i "s/PAD_MENUS = true/PAD_MENUS = $menus/" "$work/com/cleverdee/pop3/TouchOverlay.java"
cd "$work"
"$JAVA_HOME/bin/javac" -nowarn --release 11 -encoding UTF-8 -classpath "$jar" -d classes \
    ../stub/org/libsdl/app/*.java com/cleverdee/pop3/{GameActivity,GameSurface,TouchOverlay,Ui}.java
"$JAVA_HOME/bin/java" -cp "$tools/lib/d8.jar" com.android.tools.r8.D8 --release --min-api 26 --lib "$jar" \
    --classpath classes --output . classes/com/cleverdee/pop3/{GameActivity,TouchOverlay}*.class
mv classes.dex "$out/pop-$game-controls.dex"
rm -rf "$work"
