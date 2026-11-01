// SPDX-License-Identifier: Apache-2.0
import android.os.SystemClock;
import android.view.InputDevice;
import android.view.InputEvent;
import android.view.MotionEvent;
import java.lang.reflect.Method;

// Shell-only OS injector for the native producer proof. It never creates a
// foundation event or calls the input transport. All events traverse Android's
// InputDispatcher and the activity's real native AInputQueue.
public final class AndroidInputInjector {
    private static Object manager;
    private static Method inject;
    private static Method displaySetter;
    private static int display;
    private static long down;
    private static void event(int action, int... ids) throws Exception {
        MotionEvent.PointerProperties[] properties = new MotionEvent.PointerProperties[ids.length];
        MotionEvent.PointerCoords[] coordinates = new MotionEvent.PointerCoords[ids.length];
        for (int i = 0; i < ids.length; ++i) {
            properties[i] = new MotionEvent.PointerProperties();
            properties[i].id = ids[i]; properties[i].toolType = MotionEvent.TOOL_TYPE_FINGER;
            coordinates[i] = new MotionEvent.PointerCoords();
            coordinates[i].x = 180 + i * 230; coordinates[i].y = 320 + i * 120;
            coordinates[i].pressure = 1; coordinates[i].size = 1;
        }
        MotionEvent motion = MotionEvent.obtain(down, SystemClock.uptimeMillis(), action, ids.length,
            properties, coordinates, 0, 0, 1, 1, 0, 0, InputDevice.SOURCE_TOUCHSCREEN, 0);
        displaySetter.invoke(motion, display);
        if (!(Boolean)inject.invoke(manager, motion, 2)) throw new IllegalStateException("OS injection rejected");
        motion.recycle(); SystemClock.sleep(20);
    }
    public static void main(String[] args) throws Exception {
        display = Integer.parseInt(args[0]);
        Class<?> type;
        try { type = Class.forName("android.hardware.input.InputManagerGlobal"); }
        catch (ClassNotFoundException oldPlatform) { type = Class.forName("android.hardware.input.InputManager"); }
        manager = type.getDeclaredMethod("getInstance").invoke(null);
        inject = type.getDeclaredMethod("injectInputEvent", InputEvent.class, int.class);
        displaySetter = InputEvent.class.getDeclaredMethod("setDisplayId", int.class);
        displaySetter.setAccessible(true);
        down = SystemClock.uptimeMillis(); event(MotionEvent.ACTION_DOWN, 7);
        if (args.length > 1 && args[1].equals("hold")) { System.exit(0); return; }
        event(MotionEvent.ACTION_POINTER_DOWN | (1 << MotionEvent.ACTION_POINTER_INDEX_SHIFT), 7, 9);
        event(MotionEvent.ACTION_MOVE, 7, 9);
        event(MotionEvent.ACTION_POINTER_UP, 7, 9);
        event(MotionEvent.ACTION_MOVE, 9); event(MotionEvent.ACTION_UP, 9);
        down = SystemClock.uptimeMillis(); event(MotionEvent.ACTION_DOWN, 7);
        event(MotionEvent.ACTION_POINTER_DOWN | (1 << MotionEvent.ACTION_POINTER_INDEX_SHIFT), 7, 9);
        event(MotionEvent.ACTION_CANCEL, 7, 9);
        System.out.println("Two-contact, lift/recontact and Cancel events injected through Android OS.");
        System.exit(0);
    }
}
