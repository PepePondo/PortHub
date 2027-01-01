package dev.porthub.unityrunner;

import android.app.Activity;
import android.content.Context;
import android.hardware.input.InputManager;
import android.os.Build;
import android.util.Log;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;

import java.lang.reflect.Field;

/**
 * "padNames=xbox": shows the game every controller as an Xbox one. Rewired picks a button layout by the controller's name, and
 * its Android layouts for PlayStation and Nintendo controllers are for versions that passed their buttons on in the
 * controller's own order. Android has put them in its standard order since, so the game mixes them up; names Rewired doesn't know
 * get no layout at all. Its Xbox layout is Android's standard order. Only this process's copy of the name changes.
 * Made before the player starts, so this hears of a new controller before Unity reads its name. All calls on the main thread.
 */
final class PadNames implements InputManager.InputDeviceListener {
    /** Rewired reads the triggers as either pair of Android's axes under this name; as "X-Box 360 pad" only as LTRIGGER and RTRIGGER. */
    private static final String XBOX = "Xbox Wireless Controller";
    private final InputManager inputs;
    private Field name;

    PadNames(Activity a) {
        inputs = (InputManager) a.getSystemService(Context.INPUT_SERVICE);
        try {
            if (Build.VERSION.SDK_INT >= 28) System.loadLibrary("porthub_pad");   // lets apps reach the field from Android 9 on
            name = InputDevice.class.getDeclaredField("mName");
            name.setAccessible(true);
        } catch (Throwable t) { Log.w("PortHub", "Controllers keep their own names", t); return; }
        inputs.registerInputDeviceListener(this, null);
        for (int id : inputs.getInputDeviceIds()) rename(id);
    }

    void destroy() { inputs.unregisterInputDeviceListener(this); }

    @Override public void onInputDeviceAdded(int id) { rename(id); }
    @Override public void onInputDeviceChanged(int id) { rename(id); }   // Android reads the device again
    @Override public void onInputDeviceRemoved(int id) { }

    private void rename(int id) {
        InputDevice d = inputs.getInputDevice(id);   // the one Android keeps for this process, until the device changes
        if (d == null || d.getName().contains("Xbox") || d.getName().contains("X-Box") || !standard(d)) return;
        try {
            Log.i("PortHub", "Controller \"" + d.getName() + "\" is an Xbox one to the game");
            name.set(d, XBOX);
        } catch (IllegalAccessException e) { Log.w("PortHub", "Controller keeps its own name", e); }
    }

    /** Whether Android knows the controller's layout. C and Z: it only numbered the buttons, which older layouts like Rewired's expect. */
    private static boolean standard(InputDevice d) {
        if (d.isVirtual() || (d.getSources() & InputDevice.SOURCE_GAMEPAD) != InputDevice.SOURCE_GAMEPAD) return false;
        boolean[] has = d.hasKeys(KeyEvent.KEYCODE_BUTTON_A, KeyEvent.KEYCODE_BUTTON_B, KeyEvent.KEYCODE_BUTTON_X, KeyEvent.KEYCODE_BUTTON_Y,
            KeyEvent.KEYCODE_BUTTON_L1, KeyEvent.KEYCODE_BUTTON_R1, KeyEvent.KEYCODE_BUTTON_C, KeyEvent.KEYCODE_BUTTON_Z);
        for (int i = 0; i < 6; i++) if (!has[i]) return false;
        return !has[6] && !has[7] && d.getMotionRange(MotionEvent.AXIS_Z) != null && d.getMotionRange(MotionEvent.AXIS_RZ) != null;
    }
}
