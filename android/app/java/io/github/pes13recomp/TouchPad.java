package io.github.pes13recomp;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.hardware.input.InputManager;
import android.os.Handler;
import android.os.Looper;
import android.view.HapticFeedbackConstants;
import android.view.InputDevice;
import android.view.MotionEvent;
import android.view.View;

/**
 * On-screen controls for PES 2013, drawn over the game. Their state goes to
 * port/pes_touch.cpp, which presents it to the game as an ordinary controller.
 *
 * Left half: a floating stick (it centres where the thumb lands) with the
 * d-pad, L1/L2 and SELECT above it. Right half: the four face buttons, R1
 * (sprint) and R2 (dribble) next to them, START, and the dribble pad: a second
 * floating stick for the right-stick tricks, where a quick swipe is a flick.
 * The eye at the top hides everything but itself. A physical controller hides
 * the overlay and takes over; unplugging it brings the overlay back.
 */
public class TouchPad extends View implements InputManager.InputDeviceListener {
    static native int nativeAttach();
    static native void nativeDetach();
    static native void nativeState(int buttons, int lx, int ly, int rx, int ry, int l2, int r2);

    // SDL_GameControllerButton bits.
    static final int A = 0, B = 1, X = 2, Y = 3, BACK = 4, START = 6,
            L1 = 9, R1 = 10, UP = 11, DOWN = 12, LEFT = 13, RIGHT = 14;
    // Pseudo buttons for the analog triggers.
    static final int L2 = 30, R2 = 31;

    static final class Btn {
        final int bit; final String glyph, label; final int color;
        float cx, cy, r;
        Btn(int bit, String glyph, String label, int color) {
            this.bit = bit; this.glyph = glyph; this.label = label; this.color = color;
        }
        boolean hit(float x, float y, float slop) {
            float dx = x - cx, dy = y - cy;
            return dx * dx + dy * dy <= (r * slop) * (r * slop);
        }
    }

    /** A floating stick: centre where the finger lands, inside its zone. */
    static final class Stick {
        final RectF zone = new RectF();
        float homeX, homeY, cx, cy, kx, ky, radius;
        int pointer = -1;
        int ax, ay;            // -32768..32767
        void reset() { pointer = -1; ax = ay = 0; cx = kx = homeX; cy = ky = homeY; }
        void move(float x, float y) {
            float dx = x - cx, dy = y - cy;
            float d = (float) Math.sqrt(dx * dx + dy * dy);
            // Past the rim the base is dragged along, so turning back does not
            // first have to travel the whole way to the old centre.
            if (d > radius) {
                float pull = (d - radius) / d;
                cx += dx * pull; cy += dy * pull;
                dx = x - cx; dy = y - cy; d = radius;
            }
            kx = cx + dx; ky = cy + dy;
            float nx = dx / radius, ny = dy / radius;
            float m = d / radius;
            final float dead = 0.10f;      // a resting thumb is not a push
            final float full = 0.70f;      // full speed well before the rim
            if (m < dead) { ax = ay = 0; return; }
            float k = Math.min(1f, (m - dead) / (full - dead));
            ax = Math.round(nx / m * k * 32767f);
            ay = Math.round(ny / m * k * 32767f);
        }
    }

    private final Btn[] btns = {
        new Btn(A, "✕", "Passe", Color.rgb(120, 160, 255)),
        new Btn(B, "○", "Lançar", Color.rgb(255, 110, 110)),
        new Btn(X, "□", "Chutar", Color.rgb(240, 130, 220)),
        new Btn(Y, "△", "Enfiada", Color.rgb(90, 220, 170)),
        new Btn(R1, "R1", "Correr", Color.WHITE),
        new Btn(R2, "R2", "Drible", Color.rgb(255, 210, 90)),
        new Btn(L1, "L1", "", Color.WHITE),
        new Btn(L2, "L2", "", Color.WHITE),
        new Btn(UP, "▲", "", Color.WHITE),
        new Btn(DOWN, "▼", "", Color.WHITE),
        new Btn(LEFT, "◀", "", Color.WHITE),
        new Btn(RIGHT, "▶", "", Color.WHITE),
        new Btn(BACK, "SELECT", "", Color.WHITE),
        new Btn(START, "START", "", Color.WHITE),
    };
    private final Btn eye = new Btn(-1, "◉", "", Color.WHITE);
    private final Stick left = new Stick(), dribble = new Stick();
    /** The d-pad is one round pad: the angle from its centre picks one of eight
     * directions (diagonals press two arms), and the thumb can roll around it. */
    private float padX, padY, padR, padArm;
    private int padPointer = -1, padBits;
    private static final int PAD_MASK = (1 << UP) | (1 << DOWN) | (1 << LEFT) | (1 << RIGHT);
    private final int[] owner = new int[32];   // pointer id holding each button, -1 if none
    private int pressed;                         // bits, L2/R2 included
    private boolean hidden, physical, attached;
    private int sentButtons = -1, sentLx, sentLy, sentRx, sentRy, sentL2, sentR2;

    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint stroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final SharedPreferences prefs;

    public TouchPad(Context c) {
        super(c);
        prefs = c.getSharedPreferences("touchpad", Context.MODE_PRIVATE);
        hidden = prefs.getBoolean("hidden", false);
        stroke.setStyle(Paint.Style.STROKE);
        text.setTextAlign(Paint.Align.CENTER);
        java.util.Arrays.fill(owner, -1);
        InputManager im = (InputManager) c.getSystemService(Context.INPUT_SERVICE);
        if (im != null) im.registerInputDeviceListener(this, ui);
        physical = hasPhysicalController();
        ui.post(attachLoop);
    }

    // ---- attach / physical controllers ------------------------------------

    private final Runnable attachLoop = new Runnable() {
        @Override public void run() {
            if (physical) { if (attached) { nativeDetach(); attached = false; } return; }
            if (!attached) attached = nativeAttach() != 0;
            if (!attached) ui.postDelayed(this, 500);   // the game has not started SDL's pads yet
            else { sentButtons = -1; send(); }
        }
    };

    private static boolean hasPhysicalController() {
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice d = InputDevice.getDevice(id);
            if (d == null || d.isVirtual()) continue;
            int s = d.getSources();
            if ((s & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                    || (s & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK) return true;
        }
        return false;
    }

    private void devicesChanged() {
        boolean p = hasPhysicalController();
        if (p == physical) return;
        physical = p;
        releaseAll();
        ui.removeCallbacks(attachLoop);
        ui.post(attachLoop);
        invalidate();
    }

    @Override public void onInputDeviceAdded(int id) { devicesChanged(); }
    @Override public void onInputDeviceRemoved(int id) { devicesChanged(); }
    @Override public void onInputDeviceChanged(int id) { devicesChanged(); }

    // ---- layout ------------------------------------------------------------

    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) {
        float u = Math.min(w, h) / 100f;     // 1% of the short side
        float face = 7.2f * u, gap = 8.6f * u;
        float fx = w - 19f * u, fy = h - 20f * u;
        place(Y, fx, fy - gap, face);
        place(A, fx, fy + gap, face);
        place(X, fx - gap, fy, face);
        place(B, fx + gap, fy, face);
        place(R1, fx - 25f * u, fy + 9f * u, 7.5f * u);
        place(R2, fx - 25f * u, fy - 9f * u, 7.5f * u);
        place(L1, 9f * u, 9f * u, 5.5f * u);
        place(L2, 22f * u, 9f * u, 5.5f * u);
        float dx = 16.5f * u, dy = 29f * u, dg = 7f * u, dr = 5f * u;
        place(UP, dx, dy - dg, dr);
        place(DOWN, dx, dy + dg, dr);
        place(LEFT, dx - dg, dy, dr);
        place(RIGHT, dx + dg, dy, dr);
        padX = dx; padY = dy; padArm = dg; padR = dg + dr * 1.25f;
        place(BACK, w / 2f - 14f * u, 6f * u, 4.5f * u);
        place(START, w / 2f + 14f * u, 6f * u, 4.5f * u);
        eye.cx = w / 2f; eye.cy = 6f * u; eye.r = 4f * u;

        left.radius = 12f * u;
        left.zone.set(0, 42f * u, w * 0.42f, h);
        left.homeX = 22f * u; left.homeY = h - 22f * u;
        left.reset();
        dribble.radius = 9f * u;
        dribble.zone.set(w * 0.50f, 18f * u, fx - 34f * u, h);
        dribble.homeX = dribble.zone.centerX(); dribble.homeY = h - 32f * u;
        dribble.reset();
        text.setTextSize(4.2f * u);
        stroke.setStrokeWidth(0.45f * u);
    }

    private void place(int bit, float x, float y, float r) {
        for (Btn b : btns) if (b.bit == bit) { b.cx = x; b.cy = y; b.r = r; }
    }

    // ---- drawing -----------------------------------------------------------

    @Override
    protected void onDraw(Canvas c) {
        if (physical) return;
        drawButton(c, eye, hidden ? 0x50 : 0x90, false);
        if (hidden) return;
        drawStick(c, left, "");
        drawStick(c, dribble, "Dribles");
        fill.setColor(Color.argb(0x30, 0, 0, 0));
        c.drawCircle(padX, padY, padR, fill);
        stroke.setColor(Color.argb(0x60, 255, 255, 255));
        c.drawCircle(padX, padY, padR, stroke);
        for (Btn b : btns) drawButton(c, b, 0x70, isDown(b.bit));
    }

    private void drawButton(Canvas c, Btn b, int alpha, boolean down) {
        fill.setColor(down ? Color.argb(0xB0, 255, 255, 255) : Color.argb(alpha / 2, 0, 0, 0));
        c.drawCircle(b.cx, b.cy, b.r, fill);
        stroke.setColor(Color.argb(alpha + 0x40, Color.red(b.color), Color.green(b.color), Color.blue(b.color)));
        c.drawCircle(b.cx, b.cy, b.r, stroke);
        float size = text.getTextSize();
        boolean small = b.glyph.length() > 2;
        text.setTextSize(small ? size * 0.62f : b.r * 0.95f);
        text.setColor(Color.argb(alpha + 0x60, Color.red(b.color), Color.green(b.color), Color.blue(b.color)));
        c.drawText(b.glyph, b.cx, b.cy + text.getTextSize() * 0.35f, text);
        if (!b.label.isEmpty()) {
            text.setTextSize(size * 0.55f);
            text.setColor(Color.argb(alpha + 0x50, 255, 255, 255));
            c.drawText(b.label, b.cx, b.cy + b.r + size * 0.62f, text);
        }
        text.setTextSize(size);
    }

    private void drawStick(Canvas c, Stick s, String label) {
        fill.setColor(Color.argb(0x38, 0, 0, 0));
        c.drawCircle(s.cx, s.cy, s.radius, fill);
        stroke.setColor(Color.argb(0x90, 255, 255, 255));
        c.drawCircle(s.cx, s.cy, s.radius, stroke);
        fill.setColor(Color.argb(s.pointer >= 0 ? 0xC0 : 0x70, 255, 255, 255));
        c.drawCircle(s.kx, s.ky, s.radius * 0.42f, fill);
        if (!label.isEmpty()) {
            float size = text.getTextSize();
            text.setTextSize(size * 0.6f);
            text.setColor(Color.argb(0xA0, 255, 255, 255));
            c.drawText(label, s.cx, s.cy - s.radius - size * 0.4f, text);
            text.setTextSize(size);
        }
    }

    // ---- touch ---------------------------------------------------------------

    private boolean isDown(int bit) { return (pressed & (1 << bit)) != 0; }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        if (physical) return false;
        int action = e.getActionMasked();
        int idx = e.getActionIndex();
        int pid = e.getPointerId(idx);
        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN:
                down(pid, e.getX(idx), e.getY(idx));
                break;
            case MotionEvent.ACTION_MOVE:
                for (int i = 0; i < e.getPointerCount(); i++) moved(e.getPointerId(i), e.getX(i), e.getY(i));
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
                up(pid);
                break;
            case MotionEvent.ACTION_CANCEL:
                releaseAll();
                break;
        }
        send();
        invalidate();
        return true;
    }

    private void down(int pid, float x, float y) {
        if (eye.hit(x, y, 1.3f)) {
            hidden = !hidden;
            prefs.edit().putBoolean("hidden", hidden).apply();
            if (hidden) releaseAll();
            performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP);
            return;
        }
        if (hidden) return;
        if (padPointer < 0 && inPad(x, y)) {
            padPointer = pid;
            padMove(x, y);
            return;
        }
        for (Btn b : btns)
            if (((1 << b.bit) & PAD_MASK) == 0 && b.hit(x, y, 1.15f)) {
                press(b.bit, pid);
                performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP);
                return;
            }
        if (left.pointer < 0 && left.zone.contains(x, y)) {
            left.pointer = pid; left.cx = left.kx = x; left.cy = left.ky = y; left.ax = left.ay = 0;
        } else if (dribble.pointer < 0 && dribble.zone.contains(x, y)) {
            dribble.pointer = pid; dribble.cx = dribble.kx = x; dribble.cy = dribble.ky = y;
            dribble.ax = dribble.ay = 0;
        }
    }

    private void moved(int pid, float x, float y) {
        if (pid == left.pointer) { left.move(x, y); return; }
        if (pid == dribble.pointer) { dribble.move(x, y); return; }
        if (pid == padPointer) { padMove(x, y); return; }
        // A finger held on the d-pad or the face buttons slides to the next one.
        int held = -1;
        for (int bit = 0; bit < 32; bit++) if (owner[bit] == pid) held = bit;
        if (held < 0 || held == R1 || held == R2 || held == L1 || held == L2) return;
        for (Btn b : btns)
            if (b.bit != held && b.bit != R1 && b.bit != R2 && ((1 << b.bit) & PAD_MASK) == 0
                    && b.hit(x, y, 1.0f)) {
                release(held);
                press(b.bit, pid);
                return;
            }
    }

    private void up(int pid) {
        if (pid == left.pointer) left.reset();
        if (pid == dribble.pointer) dribble.reset();
        if (pid == padPointer) { padPointer = -1; padSet(0); }
        for (int bit = 0; bit < 32; bit++) if (owner[bit] == pid) release(bit);
    }

    private boolean inPad(float x, float y) {
        float dx = x - padX, dy = y - padY;
        return dx * dx + dy * dy <= padR * padR;
    }

    /** Eight 45-degree sectors; the centre (a quarter of the arm) is neutral.
     * Once held, the thumb keeps the pad even when it slides off the rim. */
    private void padMove(float x, float y) {
        float dx = x - padX, dy = y - padY;
        int bits = 0;
        if (dx * dx + dy * dy > padArm * padArm * 0.0625f) {
            final float t = 2.414f;            // tan(67.5 deg)
            float ax = Math.abs(dx), ay = Math.abs(dy);
            if (dx > 0 && ay < t * ax) bits |= 1 << RIGHT;
            if (dx < 0 && ay < t * ax) bits |= 1 << LEFT;
            if (dy > 0 && ax < t * ay) bits |= 1 << DOWN;
            if (dy < 0 && ax < t * ay) bits |= 1 << UP;
        }
        padSet(bits);
    }

    private void padSet(int bits) {
        if (bits == padBits) return;
        if (bits != 0) performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
        padBits = bits;
        pressed = (pressed & ~PAD_MASK) | bits;
    }

    private void press(int bit, int pid) { owner[bit] = pid; pressed |= 1 << bit; }
    private void release(int bit) { owner[bit] = -1; pressed &= ~(1 << bit); }

    private void releaseAll() {
        java.util.Arrays.fill(owner, -1);
        pressed = 0;
        padPointer = -1; padBits = 0;
        left.reset();
        dribble.reset();
        send();
    }

    private void send() {
        if (!attached) return;
        int buttons = pressed & 0x7FFF;
        int l2 = isDown(L2) ? 32767 : 0, r2 = isDown(R2) ? 32767 : 0;
        if (buttons == sentButtons && left.ax == sentLx && left.ay == sentLy && dribble.ax == sentRx
                && dribble.ay == sentRy && l2 == sentL2 && r2 == sentR2) return;
        sentButtons = buttons; sentLx = left.ax; sentLy = left.ay; sentRx = dribble.ax;
        sentRy = dribble.ay; sentL2 = l2; sentR2 = r2;
        nativeState(buttons, left.ax, left.ay, dribble.ax, dribble.ay, l2, r2);
    }
}
