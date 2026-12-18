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
 * The eye at the top: a tap hides everything but itself, a long press opens the
 * layout editor (drag any control, size of one or all, opacity, reset). A
 * physical controller hides the overlay and takes over; unplugging it brings
 * the overlay back.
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
        final int bit; final String glyph, label; final int color; final boolean pill;
        float cx, cy, r, hw, hh;        // as drawn
        float r0, hw0, hh0, s = 1f;     // default size and the editor's scale
        Btn(int bit, String glyph, String label, int color) { this(bit, glyph, label, color, false); }
        Btn(int bit, String glyph, String label, int color, boolean pill) {
            this.bit = bit; this.glyph = glyph; this.label = label; this.color = color; this.pill = pill;
        }
        String key() { return "b" + bit; }
        void size() { r = r0 * s; hw = hw0 * s; hh = hh0 * s; }
        boolean hit(float x, float y, float slop) {
            if (pill) return Math.abs(x - cx) <= hw * slop && Math.abs(y - cy) <= hh * slop;
            float dx = x - cx, dy = y - cy;
            return dx * dx + dy * dy <= (r * slop) * (r * slop);
        }
    }

    /** A floating stick: centre where the finger lands, inside its zone. */
    static final class Stick {
        final String key;
        final RectF zone = new RectF();
        float homeX, homeY, cx, cy, kx, ky, radius, radius0, s = 1f;
        int pointer = -1;
        int ax, ay;            // -32768..32767
        Stick(String key) { this.key = key; }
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
    private final Stick left = new Stick("lstick"), dribble = new Stick("rstick");
    /** The d-pad is one round pad: the angle from its centre picks one of eight
     * directions (diagonals press two arms), and the thumb can roll around it. */
    private float padX, padY, padR, padArm, padS = 1f, padDg0, padDr0;
    private int padPointer = -1, padBits;
    private static final int PAD_MASK = (1 << UP) | (1 << DOWN) | (1 << LEFT) | (1 << RIGHT);
    private final int[] owner = new int[32];   // pointer id holding each button, -1 if none
    private int pressed;                         // bits, L2/R2 included
    private boolean hidden, physical, attached;
    private int sentButtons = -1, sentLx, sentLy, sentRx, sentRy, sentL2, sentR2;
    private float u = 1f;
    private static final int OPACITY_DEFAULT = 0x70;
    private int opacity;                         // base alpha of the controls

    // ---- layout editor ------------------------------------------------------
    private static final long EDIT_PRESS_MS = 550;
    private boolean editing;
    private int eyePointer = -1;
    private boolean eyeLong;
    private final Runnable eyeHeld = new Runnable() {
        @Override public void run() {
            if (eyePointer < 0) return;
            eyeLong = true;
            enterEdit();
        }
    };
    private static final Object PAD_EL = new Object();
    private Object sel;                        // Btn, PAD_EL, a Stick, or null (= everything)
    private int dragPointer = -1;
    private float dragX, dragY;
    private boolean dragMoved;
    private static final int E_SIZE_DN = 0, E_SIZE_UP = 1, E_OPA_DN = 2, E_OPA_UP = 3,
            E_RESET = 4, E_DONE = 5;
    private final Btn[] edBtns = new Btn[6];

    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint stroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF pillRect = new RectF();
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final SharedPreferences prefs;

    public TouchPad(Context c) {
        super(c);
        prefs = c.getSharedPreferences("touchpad", Context.MODE_PRIVATE);
        hidden = prefs.getBoolean("hidden", false);
        opacity = prefs.getInt("opacity", OPACITY_DEFAULT);
        stroke.setStyle(Paint.Style.STROKE);
        text.setTextAlign(Paint.Align.CENTER);
        java.util.Arrays.fill(owner, -1);
        for (int i = 0; i < edBtns.length; i++) edBtns[i] = new Btn(-1, "", "", Color.WHITE, true);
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
        editing = false;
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
        u = Math.min(w, h) / 100f;     // 1% of the short side
        defaultLayout(w, h);
        loadLayout(w, h);
        applySizes();

        // Editor panel: two columns in the middle of the screen, where no
        // control sits by default.
        float colX = 12.5f * u, rowY = 8.2f * u, top = h / 2f - 8f * u;
        for (int i = 0; i < edBtns.length; i++) {
            Btn b = edBtns[i];
            b.cx = w / 2f + (i % 2 == 0 ? -colX : colX);
            b.cy = top + (i / 2) * rowY;
            b.hw0 = 11.5f * u; b.hh0 = 3.3f * u;
            b.size();
        }
        text.setTextSize(4.2f * u);
        stroke.setStrokeWidth(0.45f * u);
        invalidate();
    }

    /** The default layout, before the editor's changes. */
    private void defaultLayout(int w, int h) {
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
        padX = 16.5f * u; padY = 29f * u; padDg0 = 7f * u; padDr0 = 5f * u; padS = 1f;
        place(BACK, w / 2f - 14f * u, 6f * u, 4.5f * u);
        place(START, w / 2f + 14f * u, 6f * u, 4.5f * u);
        eye.cx = w / 2f; eye.cy = 6f * u; eye.r0 = 4f * u; eye.size();
        for (Btn b : btns) b.s = 1f;

        left.radius0 = 12f * u; left.s = 1f;
        left.zone.set(0, 42f * u, w * 0.42f, h);
        left.homeX = 22f * u; left.homeY = h - 22f * u;
        dribble.radius0 = 9f * u; dribble.s = 1f;
        dribble.zone.set(w * 0.50f, 18f * u, fx - 34f * u, h);
        dribble.homeX = dribble.zone.centerX(); dribble.homeY = h - 32f * u;
    }

    private void place(int bit, float x, float y, float r) {
        for (Btn b : btns) if (b.bit == bit) { b.cx = x; b.cy = y; b.r0 = r; }
    }

    private static boolean isPadArrow(Btn b) { return ((1 << b.bit) & PAD_MASK) != 0; }

    /** Sizes from scales; the d-pad arrows follow the pad. */
    private void applySizes() {
        for (Btn b : btns) b.size();
        float dg = padDg0 * padS, dr = padDr0 * padS;
        for (Btn b : btns) {
            if (b.bit == UP)    { b.cx = padX;      b.cy = padY - dg; b.r = dr; }
            if (b.bit == DOWN)  { b.cx = padX;      b.cy = padY + dg; b.r = dr; }
            if (b.bit == LEFT)  { b.cx = padX - dg; b.cy = padY;      b.r = dr; }
            if (b.bit == RIGHT) { b.cx = padX + dg; b.cy = padY;      b.r = dr; }
        }
        padArm = dg; padR = dg + dr * 1.25f;
        for (Stick s : new Stick[] { left, dribble }) { s.radius = s.radius0 * s.s; s.reset(); }
    }

    private static String keyOf(Object el) {
        if (el == PAD_EL) return "pad";
        if (el instanceof Stick) return ((Stick) el).key;
        return ((Btn) el).key();
    }

    /** Saved positions are fractions of the screen, so a rotation or another
     * screen keeps them in place; sizes are scales of the default. A stick
     * also keeps its touch zone, which moves with it. */
    private void loadLayout(int w, int h) {
        for (Btn b : btns) {
            if (isPadArrow(b)) continue;
            float[] v = loadEl(b.key(), 3);
            if (v != null) { b.cx = v[0] * w; b.cy = v[1] * h; b.s = v[2]; }
        }
        float[] v = loadEl("pad", 3);
        if (v != null) { padX = v[0] * w; padY = v[1] * h; padS = v[2]; }
        for (Stick s : new Stick[] { left, dribble }) {
            v = loadEl(s.key, 3);
            if (v != null) { s.homeX = v[0] * w; s.homeY = v[1] * h; s.s = v[2]; }
            v = loadEl(s.key + "z", 4);
            if (v != null) s.zone.set(v[0] * w, v[1] * h, v[2] * w, v[3] * h);
        }
    }

    private float[] loadEl(String key, int n) {
        String s = prefs.getString("L_" + key, null);
        if (s == null) return null;
        String[] p = s.split(",");
        if (p.length != n) return null;
        float[] v = new float[n];
        try {
            for (int i = 0; i < n; i++) v[i] = Float.parseFloat(p[i]);
        } catch (NumberFormatException e) {
            return null;
        }
        return v;
    }

    private void saveEl(Object el) {
        float w = getWidth(), h = getHeight();
        float x, y, s;
        SharedPreferences.Editor ed = prefs.edit();
        if (el == PAD_EL) { x = padX; y = padY; s = padS; }
        else if (el instanceof Stick) {
            Stick k = (Stick) el;
            x = k.homeX; y = k.homeY; s = k.s;
            ed.putString("L_" + k.key + "z", (k.zone.left / w) + "," + (k.zone.top / h) + ","
                    + (k.zone.right / w) + "," + (k.zone.bottom / h));
        }
        else { Btn b = (Btn) el; x = b.cx; y = b.cy; s = b.s; }
        ed.putString("L_" + keyOf(el), (x / w) + "," + (y / h) + "," + s).apply();
    }

    // ---- drawing -----------------------------------------------------------

    @Override
    protected void onDraw(Canvas c) {
        if (physical) return;
        if (editing) { drawEditor(c); return; }
        drawButton(c, eye, hidden ? 0x50 : Math.max(0x60, rel(0x90)), false);
        if (hidden) return;
        drawStick(c, left, "");
        drawStick(c, dribble, "Dribles");
        drawPad(c);
        for (Btn b : btns) drawButton(c, b, opacity, isDown(b.bit));
    }

    /** An alpha relative to the default opacity, as the overlay had before the editor. */
    private int rel(int a) { return Math.min(0xFF, a * opacity / OPACITY_DEFAULT); }

    private void drawPad(Canvas c) {
        fill.setColor(Color.argb(rel(0x30), 0, 0, 0));
        c.drawCircle(padX, padY, padR, fill);
        stroke.setColor(Color.argb(rel(0x60), 255, 255, 255));
        c.drawCircle(padX, padY, padR, stroke);
    }

    private void drawButton(Canvas c, Btn b, int alpha, boolean down) {
        fill.setColor(down ? Color.argb(0xB0, 255, 255, 255) : Color.argb(alpha / 2, 0, 0, 0));
        c.drawCircle(b.cx, b.cy, b.r, fill);
        stroke.setColor(Color.argb(Math.min(0xFF, alpha + 0x40), Color.red(b.color), Color.green(b.color), Color.blue(b.color)));
        c.drawCircle(b.cx, b.cy, b.r, stroke);
        float size = text.getTextSize();
        boolean small = b.glyph.length() > 2;
        text.setTextSize(small ? size * 0.62f * Math.max(0.8f, Math.min(1.4f, b.s)) : b.r * 0.95f);
        text.setColor(Color.argb(Math.min(0xFF, alpha + 0x60), Color.red(b.color), Color.green(b.color), Color.blue(b.color)));
        c.drawText(b.glyph, b.cx, b.cy + text.getTextSize() * 0.35f, text);
        if (!b.label.isEmpty()) {
            text.setTextSize(size * 0.55f * Math.max(0.8f, Math.min(1.3f, b.s)));
            text.setColor(Color.argb(Math.min(0xFF, alpha + 0x50), 255, 255, 255));
            c.drawText(b.label, b.cx, b.cy + b.r + size * 0.62f, text);
        }
        text.setTextSize(size);
    }

    private void drawStick(Canvas c, Stick s, String label) {
        fill.setColor(Color.argb(rel(0x38), 0, 0, 0));
        c.drawCircle(s.cx, s.cy, s.radius, fill);
        stroke.setColor(Color.argb(rel(0x90), 255, 255, 255));
        c.drawCircle(s.cx, s.cy, s.radius, stroke);
        fill.setColor(Color.argb(s.pointer >= 0 ? 0xC0 : rel(0x70), 255, 255, 255));
        c.drawCircle(s.kx, s.ky, s.radius * 0.42f, fill);
        if (!label.isEmpty()) {
            float size = text.getTextSize();
            text.setTextSize(size * 0.6f);
            text.setColor(Color.argb(rel(0xA0), 255, 255, 255));
            c.drawText(label, s.cx, s.cy - s.radius - size * 0.4f, text);
            text.setTextSize(size);
        }
    }

    private void drawEditor(Canvas c) {
        c.drawColor(Color.argb(0x70, 0, 0, 0));
        drawButton(c, eye, 0xA0, false);
        // Each stick's touch zone, faintly, so moving it shows where it answers.
        for (Stick s : new Stick[] { left, dribble }) {
            fill.setColor(Color.argb(0x18, 255, 255, 255));
            c.drawRect(s.zone, fill);
        }
        drawStick(c, left, "");
        drawStick(c, dribble, "Dribles");
        drawPad(c);
        for (Btn b : btns) drawButton(c, b, opacity, false);
        // The selection (or everything) gets a yellow halo.
        stroke.setColor(sel == null ? Color.argb(0x70, 255, 220, 60) : Color.argb(0xE0, 255, 220, 60));
        for (Object el : elements())
            if (sel == null || sel == el) haloOf(c, el);

        float size = text.getTextSize();
        float w2 = getWidth() / 2f;
        text.setColor(Color.WHITE);
        text.setTextSize(size * 0.7f);
        float top = edBtns[0].cy - edBtns[0].hh - 5.5f * u;
        c.drawText("Editar controles: arraste para mover", w2, top, text);
        text.setTextSize(size * 0.52f);
        c.drawText(sel == null ? "Nada escolhido: Tamanho muda todos. Toque num controle para escolher."
                               : "Tamanho muda só o escolhido. Toque fora para escolher todos.",
                w2, top + 3.4f * u, text);
        for (int i = 0; i < edBtns.length; i++) {
            Btn b = edBtns[i];
            fill.setColor(Color.argb(0xC8, 20, 20, 24));
            stroke.setColor(Color.argb(0xD0, i == E_DONE ? 120 : 255, 255, i == E_DONE ? 120 : 255));
            pillRect.set(b.cx - b.hw, b.cy - b.hh, b.cx + b.hw, b.cy + b.hh);
            c.drawRoundRect(pillRect, b.hh, b.hh, fill);
            c.drawRoundRect(pillRect, b.hh, b.hh, stroke);
            text.setColor(Color.WHITE);
            text.setTextSize(b.hh * 0.78f);
            c.drawText(edLabel(i), b.cx, b.cy + text.getTextSize() * 0.35f, text);
        }
        text.setTextSize(size);
    }

    private String edLabel(int i) {
        switch (i) {
            case E_SIZE_DN: return "Tamanho −";
            case E_SIZE_UP: return "Tamanho +";
            case E_OPA_DN:  return "Opacidade −";
            case E_OPA_UP:  return "Opacidade + (" + Math.round(opacity * 100f / 0xC0) + "%)";
            case E_RESET:   return "Voltar ao padrão";
            default:        return "Pronto";
        }
    }

    private java.util.List<Object> elements() {
        java.util.ArrayList<Object> l = new java.util.ArrayList<>();
        for (Btn b : btns) if (!isPadArrow(b)) l.add(b);
        l.add(PAD_EL);
        l.add(left);
        l.add(dribble);
        return l;
    }

    private void haloOf(Canvas c, Object el) {
        float pad = 1.0f * u;
        if (el == PAD_EL) { c.drawCircle(padX, padY, padR + pad, stroke); return; }
        if (el instanceof Stick) { Stick s = (Stick) el; c.drawCircle(s.homeX, s.homeY, s.radius + pad, stroke); return; }
        Btn b = (Btn) el;
        c.drawCircle(b.cx, b.cy, b.r + pad, stroke);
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
                eyePointer = -1; ui.removeCallbacks(eyeHeld);
                dragPointer = -1;
                releaseAll();
                break;
        }
        send();
        invalidate();
        return true;
    }

    private void down(int pid, float x, float y) {
        if (eye.hit(x, y, 1.3f)) {
            // Tap: hide/show (or leave the editor). Long press: the editor.
            eyePointer = pid; eyeLong = false;
            ui.removeCallbacks(eyeHeld);
            ui.postDelayed(eyeHeld, EDIT_PRESS_MS);
            return;
        }
        if (editing) { editDown(pid, x, y); return; }
        if (hidden) return;
        if (padPointer < 0 && inPad(x, y)) {
            padPointer = pid;
            padMove(x, y);
            return;
        }
        for (Btn b : btns)
            if (!isPadArrow(b) && b.hit(x, y, 1.15f)) {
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
        if (editing) { editMove(pid, x, y); return; }
        if (pid == left.pointer) { left.move(x, y); return; }
        if (pid == dribble.pointer) { dribble.move(x, y); return; }
        if (pid == padPointer) { padMove(x, y); return; }
        // A finger held on the face buttons slides to the next one.
        int held = -1;
        for (int bit = 0; bit < 32; bit++) if (owner[bit] == pid) held = bit;
        if (held < 0 || held == R1 || held == R2 || held == L1 || held == L2) return;
        for (Btn b : btns)
            if (b.bit != held && b.bit != R1 && b.bit != R2 && !isPadArrow(b)
                    && b.hit(x, y, 1.0f)) {
                release(held);
                press(b.bit, pid);
                return;
            }
    }

    private void up(int pid) {
        if (pid == eyePointer) {
            eyePointer = -1;
            ui.removeCallbacks(eyeHeld);
            if (!eyeLong) {
                if (editing) leaveEdit();
                else {
                    hidden = !hidden;
                    prefs.edit().putBoolean("hidden", hidden).apply();
                    if (hidden) releaseAll();
                    performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP);
                }
            }
            return;
        }
        if (editing) { editUp(pid); return; }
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

    /** While the editor is open the game gets a neutral pad. */
    private void send() {
        if (!attached) return;
        int buttons = editing ? 0 : pressed & 0x7FFF;
        int l2 = !editing && isDown(L2) ? 32767 : 0, r2 = !editing && isDown(R2) ? 32767 : 0;
        int lx = editing ? 0 : left.ax, ly = editing ? 0 : left.ay;
        int rx = editing ? 0 : dribble.ax, ry = editing ? 0 : dribble.ay;
        if (buttons == sentButtons && lx == sentLx && ly == sentLy && rx == sentRx
                && ry == sentRy && l2 == sentL2 && r2 == sentR2) return;
        sentButtons = buttons; sentLx = lx; sentLy = ly; sentRx = rx;
        sentRy = ry; sentL2 = l2; sentR2 = r2;
        nativeState(buttons, lx, ly, rx, ry, l2, r2);
    }

    // ---- layout editor ------------------------------------------------------

    private void enterEdit() {
        releaseAll();
        editing = true;
        hidden = false;
        prefs.edit().putBoolean("hidden", false).apply();
        sel = null;
        dragPointer = -1;
        performHapticFeedback(HapticFeedbackConstants.LONG_PRESS);
        send();
        invalidate();
    }

    private void leaveEdit() {
        editing = false;
        sel = null;
        dragPointer = -1;
        performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP);
        sentButtons = -1;
        send();
        invalidate();
    }

    private Object elementAt(float x, float y) {
        for (Btn b : btns) if (!isPadArrow(b) && b.hit(x, y, 1.1f)) return b;
        if (inPad(x, y)) return PAD_EL;
        for (Stick s : new Stick[] { left, dribble }) {
            float dx = x - s.homeX, dy = y - s.homeY;
            if (dx * dx + dy * dy <= s.radius * s.radius) return s;
        }
        return null;
    }

    private void editDown(int pid, float x, float y) {
        for (int i = 0; i < edBtns.length; i++)
            if (edBtns[i].hit(x, y, 1.05f)) { editAction(i); return; }
        if (dragPointer >= 0) return;
        Object el = elementAt(x, y);
        sel = el;
        if (el != null) {
            dragPointer = pid; dragX = x; dragY = y; dragMoved = false;
            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
        }
    }

    private void editMove(int pid, float x, float y) {
        if (pid != dragPointer || sel == null) return;
        float dx = x - dragX, dy = y - dragY;
        dragX = x; dragY = y;
        if (dx == 0f && dy == 0f) return;
        dragMoved = true;
        float w = getWidth(), h = getHeight();
        if (sel == PAD_EL) {
            padX = clamp(padX + dx, 0, w); padY = clamp(padY + dy, 0, h);
        } else if (sel instanceof Stick) {
            Stick s = (Stick) sel;
            float nx = clamp(s.homeX + dx, 0, w), ny = clamp(s.homeY + dy, 0, h);
            // The zone moves with the stick and stays on screen.
            float zx = clamp(nx - s.homeX, -s.zone.left, w - s.zone.right);
            float zy = clamp(ny - s.homeY, -s.zone.top, h - s.zone.bottom);
            s.zone.offset(zx, zy);
            s.homeX = nx; s.homeY = ny;
        } else {
            Btn b = (Btn) sel;
            b.cx = clamp(b.cx + dx, 0, w); b.cy = clamp(b.cy + dy, 0, h);
        }
        applySizes();
    }

    private void editUp(int pid) {
        if (pid != dragPointer) return;
        dragPointer = -1;
        if (dragMoved && sel != null) saveEl(sel);
    }

    private static float clamp(float v, float lo, float hi) { return Math.max(lo, Math.min(hi, v)); }

    private void scaleEl(Object el, float k) {
        if (el == PAD_EL) padS = clamp(padS * k, 0.5f, 2.2f);
        else if (el instanceof Stick) { Stick s = (Stick) el; s.s = clamp(s.s * k, 0.5f, 2.2f); }
        else { Btn b = (Btn) el; b.s = clamp(b.s * k, 0.5f, 2.2f); }
        saveEl(el);
    }

    private void editAction(int i) {
        performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP);
        switch (i) {
            case E_SIZE_DN:
            case E_SIZE_UP: {
                float k = i == E_SIZE_UP ? 1.1f : 1f / 1.1f;
                if (sel != null) scaleEl(sel, k);
                else for (Object el : elements()) scaleEl(el, k);
                break;
            }
            case E_OPA_DN: opacity = Math.max(0x18, opacity - 0x12); prefs.edit().putInt("opacity", opacity).apply(); break;
            case E_OPA_UP: opacity = Math.min(0xC0, opacity + 0x12); prefs.edit().putInt("opacity", opacity).apply(); break;
            case E_RESET: {
                SharedPreferences.Editor ed = prefs.edit();
                for (String k : prefs.getAll().keySet()) if (k.startsWith("L_")) ed.remove(k);
                ed.remove("opacity").apply();
                opacity = OPACITY_DEFAULT;
                sel = null;
                defaultLayout(getWidth(), getHeight());
                break;
            }
            default: leaveEdit(); break;
        }
        applySizes();
        invalidate();
    }
}
