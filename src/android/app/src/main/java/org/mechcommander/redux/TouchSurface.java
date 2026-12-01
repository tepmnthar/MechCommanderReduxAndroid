package org.mechcommander.redux;

import android.content.Context;
import android.os.Handler;
import android.os.Looper;
import android.view.InputDevice;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.View;
import android.view.ViewConfiguration;
import org.libsdl.app.SDLSurface;
import java.util.concurrent.atomic.AtomicBoolean;

/** Only fingers enter this recognizer. SDL keeps its existing mouse, pen and keyboard paths. */
final class TouchSurface extends SDLSurface {
    private enum State { IDLE, AIM, MOVED, LEFT, CHORD, RIGHT, PAN, DRAIN }
    private static final int BEGIN = 0, MOVE = 1, LEFT_DOWN = 2, LEFT_UP = 3,
            RIGHT_DOWN = 4, RIGHT_UP = 5, SCROLL = 6, END = 7, MOUSE = 8, CANCEL = 9,
            TAP = 10, DOUBLE_TAP = 11, ESCAPE = 12, PAUSE_ABORT = 13, PAUSE_RESUME = 14,
            CHORD_BEGIN = 15, CHORD_TAP = 16, DRAG_THRESHOLD = 17,
            POINTER_BEGIN = 18, POINTER_MOVE = 19, POINTER_END = 20;
    private static final int RIGHT_HOLD_MS = 200;
    private final AtomicBoolean sceneChanged = new AtomicBoolean();
    private final Handler timer = new Handler(Looper.getMainLooper());
    int holdDelay = ViewConfiguration.getLongPressTimeout();
    int doubleTapInterval = ViewConfiguration.getDoubleTapTimeout();
    private final int slop;
    private final int doubleTapSlop;
    private long lastTapUp = -1;
    private float lastTapX, lastTapY;
    private State state = State.IDLE;
    private int first, second;
    private float anchorX, anchorY, x, y, secondX, secondY, firstChordX, firstChordY, centerX, centerY;
    private boolean touchEnabled = true;
    private boolean touchSource;
    private boolean chordMoved, chordReleased, scrolling, dragThreshold;
    private boolean dragOnMovement;
    private long deadline;

    TouchSurface(Context context) {
        super(context);
        slop = ViewConfiguration.get(context).getScaledTouchSlop();
        doubleTapSlop = ViewConfiguration.get(context).getScaledDoubleTapSlop();
    }

    private static native void input(int action, float x, float y);

    void escape() {
        resetRecognizer();
        input(ESCAPE, 0, 0);
    }

    void pauseAction(boolean abort) {
        resetRecognizer();
        input(abort ? PAUSE_ABORT : PAUSE_RESUME, 0, 0);
    }

    private void hold() {
        applySceneChange();
        if (state == State.AIM) {
            state = State.LEFT;
            input(LEFT_DOWN, anchorX, anchorY);
        } else if (state == State.CHORD && !chordMoved) {
            state = State.RIGHT;
            input(RIGHT_DOWN, anchorX, anchorY);
        }
    }

    private final Runnable holdTimer = this::hold;

    private void schedule(long when) {
        timer.removeCallbacks(holdTimer);
        deadline = when;
        timer.postAtTime(holdTimer, when);
    }

    private void finish() {
        timer.removeCallbacks(holdTimer);
        if (state == State.LEFT) input(LEFT_UP, x, y);
        if (state == State.RIGHT) input(RIGHT_UP, x, y);
        if (state != State.IDLE) input(END, 0, 0);
        state = State.IDLE;
    }

    // Called on the SDL thread. A fresh touch can reach the UI queue before the posted reset.
    void battlefieldExited() {
        sceneChanged.set(true);
        timer.post(this::applySceneChange);
    }

    private void applySceneChange() {
        if (sceneChanged.compareAndSet(true, false)) cancelGesture();
    }

    boolean acceptOverlayInput() {
        applySceneChange();
        if (!hasWindowFocus()) return false;
        touchSource = true;
        clearTapHistory();
        return true;
    }

    void clearTapHistory() { lastTapUp = -1; }

    void pointerPosition(boolean begin, float x, float y) {
        input(begin ? POINTER_BEGIN : POINTER_MOVE, x, y);
    }

    void endPointer() { input(POINTER_END, 0, 0); }

    private void resetRecognizer() {
        lastTapUp = -1;
        timer.removeCallbacks(holdTimer);
        state = State.IDLE;
    }

    void cancelGesture() {
        resetRecognizer();
        input(CANCEL, 0, 0); // Commands may remain armed between gestures.
    }

    @Override public void surfaceDestroyed(SurfaceHolder holder) {
        cancelGesture();
        super.surfaceDestroyed(holder);
    }

    void setTouchEnabled(boolean enabled) {
        if (!enabled) externalPointer();
        touchEnabled = enabled;
    }

    void externalPointer() {
        if (touchSource) {
            resetRecognizer();
            input(MOUSE, 0, 0);
            touchSource = false;
        }
    }

    @Override public boolean onCapturedPointerEvent(MotionEvent event) {
        externalPointer();
        return super.onCapturedPointerEvent(event);
    }

    @Override public boolean onTouch(View view, MotionEvent e) {
        applySceneChange();
        int action = e.getActionMasked();
        int index = e.getActionIndex();
        int tool = e.getToolType(index);
        // SDL can turn unhandled touchscreen contacts into mouse clicks.
        if (!touchEnabled && (tool == MotionEvent.TOOL_TYPE_FINGER ||
                (tool == MotionEvent.TOOL_TYPE_UNKNOWN && e.isFromSource(InputDevice.SOURCE_TOUCHSCREEN)))) {
            return true;
        }
        if (action == MotionEvent.ACTION_CANCEL) {
            cancelGesture();
            return true;
        }
        if (tool != MotionEvent.TOOL_TYPE_FINGER) {
            externalPointer();
            return super.onTouch(view, e);
        }
        if (action == MotionEvent.ACTION_DOWN) {
            if (state != State.IDLE) cancelGesture();
            requestUnbufferedDispatch(e);
            touchSource = true;
            state = State.AIM;
            first = e.getPointerId(0);
            second = -1;
            anchorX = x = e.getX();
            anchorY = y = e.getY();
            input(BEGIN, x, y);
            int delay = holdDelay;
            dragThreshold = false;
            dragOnMovement = delay == 0;
            if (dragOnMovement) deadline = Long.MAX_VALUE;
            else schedule(e.getEventTime() + delay);
            return true;
        }
        if (state == State.IDLE) return true;
        if (action == MotionEvent.ACTION_MOVE) {
            for (int h = 0; h < e.getHistorySize(); ++h) sample(e, h);
            sample(e, -1);
            return true;
        }
        if (action == MotionEvent.ACTION_POINTER_DOWN && e.getPointerCount() == 2 && state == State.AIM) {
            sample(e, -1); // POINTER_DOWN can also carry the first finger's latest coordinates.
            if (state != State.AIM) return true;
            second = e.getPointerId(index);
            secondX = e.getX(index);
            secondY = e.getY(index);
            int a = e.findPointerIndex(first);
            firstChordX = x = e.getX(a);
            firstChordY = y = e.getY(a);
            centerX = (x + secondX) / 2;
            centerY = (y + secondY) / 2;
            chordMoved = chordReleased = scrolling = false;
            input(CHORD_BEGIN, 0, 0);
            state = State.CHORD;
            schedule(e.getEventTime() + RIGHT_HOLD_MS);
            return true;
        }
        if (action == MotionEvent.ACTION_POINTER_UP || action == MotionEvent.ACTION_UP) {
            // Some input devices deliver the last displacement only with UP.
            sample(e, -1);
            int id = e.getPointerId(index);
            if ((state == State.CHORD || state == State.RIGHT) && !chordMoved && !chordReleased &&
                    (id == first || id == second)) {
                input(CHORD_TAP, 0, 0);
                chordReleased = true;
            }
            if (state == State.AIM && id == first && action == MotionEvent.ACTION_UP) {
                long interval = e.getDownTime() - lastTapUp;
                // A stationary hold in movement mode is one click, but cannot form half of a double tap.
                boolean brief = !dragOnMovement || e.getEventTime() - e.getDownTime() < ViewConfiguration.getLongPressTimeout();
                boolean twice = brief && lastTapUp >= 0 && interval >= 0 &&
                        interval <= doubleTapInterval &&
                        Math.hypot(anchorX - lastTapX, anchorY - lastTapY) <= doubleTapSlop;
                input(twice ? DOUBLE_TAP : TAP, x, y);
                // Report adjacent candidates. Only Redux knows whether the previous tap
                // was consumed by an overlay command or already completed a run pair.
                lastTapUp = brief ? e.getEventTime() : -1;
                lastTapX = anchorX;
                lastTapY = anchorY;
            } else if (state == State.CHORD && !chordMoved && (id == first || id == second)) {
                lastTapUp = -1;
                state = State.RIGHT;
                x = anchorX;
                y = anchorY;
                input(RIGHT_DOWN, x, y);
            } else {
                lastTapUp = -1;
            }
            if (action == MotionEvent.ACTION_POINTER_UP && id != first && id != second) return true;
            if (id == first && state == State.RIGHT && action == MotionEvent.ACTION_POINTER_UP) {
                first = -1; // The second finger can keep holding at this location.
            } else if (action == MotionEvent.ACTION_UP || state == State.PAN || state == State.CHORD ||
                    (id == first && state != State.RIGHT) || (id == second && state == State.RIGHT)) {
                finish();
                if (action != MotionEvent.ACTION_UP) state = State.DRAIN;
            }
        }
        return true;
    }

    private void sample(MotionEvent e, int history) {
        int a = e.findPointerIndex(first);
        if (a < 0 || state == State.DRAIN) return;
        x = history < 0 ? e.getX(a) : e.getHistoricalX(a, history);
        y = history < 0 ? e.getY(a) : e.getHistoricalY(a, history);
        long time = history < 0 ? e.getEventTime() : e.getHistoricalEventTime(history);
        if ((state == State.AIM || state == State.CHORD) && time >= deadline) hold();
        if (state == State.AIM && Math.hypot(x - anchorX, y - anchorY) > slop) {
            timer.removeCallbacks(holdTimer);
            if (dragOnMovement) hold(); // Press at the original target before moving to the new position.
            else state = State.MOVED;
        }
        if (state == State.LEFT) {
            if (!dragThreshold && Math.hypot(x - anchorX, y - anchorY) > slop) {
                dragThreshold = true;
                input(DRAG_THRESHOLD, x, y);
            }
            input(MOVE, x, y);
            return;
        }
        // The engine decides at CHORD_BEGIN whether this is an ordinary right hold or
        // a cancellation gesture. A reserved chord can still become a pan after 200 ms.
        if (state == State.RIGHT) input(MOVE, x, y);
        int b = e.findPointerIndex(second);
        if (b < 0 || (state != State.CHORD && state != State.PAN && state != State.RIGHT)) return;
        float bx = history < 0 ? e.getX(b) : e.getHistoricalX(b, history);
        float by = history < 0 ? e.getY(b) : e.getHistoricalY(b, history);
        float cx = (x + bx) / 2, cy = (y + by) / 2;
        float dx = cx - centerX, dy = cy - centerY;
        if (!scrolling) {
            if (Math.hypot(x - anchorX, y - anchorY) > slop || Math.hypot(bx - secondX, by - secondY) > slop) {
                chordMoved = true;
                timer.removeCallbacks(holdTimer);
            }
            // A stationary anchor with the other finger spreading is not a pan.
            float commonDirection = (x - firstChordX) * (bx - secondX) + (y - firstChordY) * (by - secondY);
            if (Math.hypot(dx, dy) <= slop || commonDirection <= 0) return;
            scrolling = true;
            if (state == State.CHORD) state = State.PAN;
            timer.removeCallbacks(holdTimer);
        }
        if (dx != 0 || dy != 0) input(SCROLL, dx, dy);
        centerX = cx;
        centerY = cy;
    }
}
