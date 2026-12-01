// Android 15 shell-side test driver. Injects the same pointer IDs, action indexes and sources
// as a touchscreen, through InputManager. It is never compiled into the game APK.
import android.os.SystemClock;
import android.view.InputDevice;
import android.view.InputEvent;
import android.view.MotionEvent;
import java.lang.reflect.Method;
import java.util.ArrayList;

public class TouchGestureProbe {
    public static void main(String[] args) throws Exception {
        Class<?> type = Class.forName("android.hardware.input.InputManagerGlobal");
        Object manager = type.getMethod("getInstance").invoke(null);
        Method inject = type.getMethod("injectInputEvent", InputEvent.class, int.class);
        ArrayList<Integer> ids = new ArrayList<>();
        ArrayList<MotionEvent.PointerCoords> positions = new ArrayList<>();
        long start = 0;
        for (String command : args) {
            String[] fields = command.split(":");
            if (fields[0].equals("wait")) {
                SystemClock.sleep(Long.parseLong(fields[1]));
                continue;
            }
            boolean mouse = fields[0].equals("hover");
            int action;
            int index = -1;
            switch (fields[0]) {
                case "hover":
                case "down":
                    index = ids.size();
                    if (ids.isEmpty()) start = SystemClock.uptimeMillis();
                    ids.add(Integer.parseInt(fields[1]));
                    MotionEvent.PointerCoords point = new MotionEvent.PointerCoords();
                    point.pressure = point.size = 1;
                    point.x = Float.parseFloat(fields[2]);
                    point.y = Float.parseFloat(fields[3]);
                    positions.add(point);
                    action = index == 0 ? MotionEvent.ACTION_DOWN : MotionEvent.ACTION_POINTER_DOWN | index << 8;
                    if (mouse) action = MotionEvent.ACTION_HOVER_MOVE;
                    break;
                case "move":
                    for (int n = 1; n < fields.length; n += 3) {
                        MotionEvent.PointerCoords p = positions.get(ids.indexOf(Integer.parseInt(fields[n])));
                        p.x = Float.parseFloat(fields[n + 1]);
                        p.y = Float.parseFloat(fields[n + 2]);
                    }
                    action = MotionEvent.ACTION_MOVE;
                    break;
                case "up":
                    index = ids.indexOf(Integer.parseInt(fields[1]));
                    action = ids.size() == 1 ? MotionEvent.ACTION_UP : MotionEvent.ACTION_POINTER_UP | index << 8;
                    break;
                case "cancel": action = MotionEvent.ACTION_CANCEL; break;
                default: throw new IllegalArgumentException(command);
            }
            MotionEvent.PointerProperties[] props = new MotionEvent.PointerProperties[ids.size()];
            for (int i = 0; i < props.length; i++) {
                props[i] = new MotionEvent.PointerProperties();
                props[i].id = ids.get(i);
                props[i].toolType = mouse ? MotionEvent.TOOL_TYPE_MOUSE : MotionEvent.TOOL_TYPE_FINGER;
            }
            MotionEvent event = MotionEvent.obtain(start, SystemClock.uptimeMillis(), action, ids.size(), props,
                positions.toArray(new MotionEvent.PointerCoords[0]), 0, 0, 1, 1, 0, 0,
                mouse ? InputDevice.SOURCE_MOUSE : InputDevice.SOURCE_TOUCHSCREEN, 0);
            boolean ok = (boolean) inject.invoke(manager, event, 2);
            event.recycle();
            if (!ok) throw new IllegalStateException(command);
            if (fields[0].equals("up")) { ids.remove(index); positions.remove(index); }
            if (mouse || fields[0].equals("cancel")) { ids.clear(); positions.clear(); }
        }
    }
}
