package com.churma.zelda3;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.util.SparseIntArray;
import android.view.MotionEvent;
import android.view.View;

import java.util.ArrayList;
import java.util.List;

public class TouchControlsView extends View {
    private static final int BIT_B = 1;
    private static final int BIT_Y = 2;
    private static final int BIT_SELECT = 4;
    private static final int BIT_START = 8;
    private static final int BIT_UP = 16;
    private static final int BIT_DOWN = 32;
    private static final int BIT_LEFT = 64;
    private static final int BIT_RIGHT = 128;
    private static final int BIT_A = 256;
    private static final int BIT_X = 512;
    private static final int BIT_L = 1024;
    private static final int BIT_R = 2048;

    private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);

    private final SparseIntArray pointers = new SparseIntArray();
    private final List<Circle> circles = new ArrayList<>();
    private final List<Rect> rects = new ArrayList<>();
    private final RectF menuRect = new RectF();
    private OnMenuListener menuListener;
    private boolean controlsHidden;

    interface OnMenuListener {
        void onMenu();
    }

    void setMenuListener(OnMenuListener listener) {
        menuListener = listener;
    }

    void setControlsHidden(boolean hidden) {
        if (controlsHidden == hidden) return;
        controlsHidden = hidden;
        if (hidden) pointers.clear();
        invalidate();
    }

    private float dpadCx, dpadCy, dpadRadius;
    private int buttons;

    public TouchControlsView(Context context) {
        super(context);
        setClickable(true);
        setFocusable(false);
        fillPaint.setStyle(Paint.Style.FILL);
        strokePaint.setStyle(Paint.Style.STROKE);
        strokePaint.setStrokeWidth(dp(1.5f));
        textPaint.setColor(Color.WHITE);
        textPaint.setTextAlign(Paint.Align.CENTER);
        textPaint.setFakeBoldText(true);
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        circles.clear();
        rects.clear();

        float margin = dp(18);
        float menuW = dp(82), menuH = dp(34);
        menuRect.set((w - menuW) / 2f, margin, (w + menuW) / 2f, margin + menuH);
        dpadRadius = Math.max(dp(95), Math.min(w, h) * 0.20f);
        dpadCx = margin + dpadRadius;
        dpadCy = h - margin - dpadRadius;

        float actionRadius = dpadRadius * 0.31f;
        float step = actionRadius * 1.25f;
        float ax = w - margin - actionRadius * 2.2f;
        float ay = h - margin - actionRadius * 2.0f;
        circles.add(new Circle(ax, ay - step, actionRadius, BIT_X, "X"));
        circles.add(new Circle(ax, ay + step, actionRadius, BIT_B, "B"));
        circles.add(new Circle(ax - step, ay, actionRadius, BIT_Y, "Y"));
        circles.add(new Circle(ax + step, ay, actionRadius, BIT_A, "A"));

        float shoulderW = dpadRadius * 1.1f;
        float shoulderH = dpadRadius * 0.5f;
        rects.add(new Rect(margin, margin, margin + shoulderW, margin + shoulderH, BIT_L, "L"));
        rects.add(new Rect(w - margin - shoulderW, margin, w - margin, margin + shoulderH, BIT_R, "R"));

        float smallW = dpadRadius * 0.9f;
        float smallH = dpadRadius * 0.42f;
        float smallY = h - margin - smallH;
        rects.add(new Rect(w / 2f - smallW - dpadRadius * 0.1f, smallY,
                w / 2f - dpadRadius * 0.1f, smallY + smallH, BIT_SELECT, "Select"));
        rects.add(new Rect(w / 2f + dpadRadius * 0.1f, smallY,
                w / 2f + dpadRadius * 0.1f + smallW, smallY + smallH, BIT_START, "Start"));
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        if (event.getActionMasked() == MotionEvent.ACTION_DOWN
                && menuRect.contains(event.getX(), event.getY())) {
            if (menuListener != null) menuListener.onMenu();
            return true;
        }
        if (controlsHidden) return true;
        switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN:
            case MotionEvent.ACTION_MOVE:
                for (int i = 0; i < event.getPointerCount(); i++)
                    pointers.put(event.getPointerId(i), hit(event.getX(i), event.getY(i)));
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
                pointers.delete(event.getPointerId(event.getActionIndex()));
                break;
            case MotionEvent.ACTION_CANCEL:
                pointers.clear();
                break;
            default:
                return true;
        }
        updateButtons();
        invalidate();
        return true;
    }

    void releaseAll() {
        pointers.clear();
        buttons = 0;
        GameActivity.nativeSetTouchButtons(0);
        invalidate();
    }

    private void updateButtons() {
        int mask = 0;
        for (int i = 0; i < pointers.size(); i++)
            mask |= pointers.valueAt(i);
        if (mask == buttons) return;
        buttons = mask;
        GameActivity.nativeSetTouchButtons(mask);
    }

    private int hit(float x, float y) {
        for (Circle circle : circles) {
            float dx = x - circle.cx;
            float dy = y - circle.cy;
            if (dx * dx + dy * dy <= circle.radius * circle.radius) return circle.bit;
        }
        for (Rect rect : rects) {
            if (rect.contains(x, y)) return rect.bit;
        }
        float dx = x - dpadCx;
        float dy = y - dpadCy;
        if (dx * dx + dy * dy > dpadRadius * dpadRadius) return 0;
        float threshold = dpadRadius * 0.28f;
        int bits = 0;
        if (dy < -threshold) bits |= BIT_UP;
        if (dy > threshold) bits |= BIT_DOWN;
        if (dx < -threshold) bits |= BIT_LEFT;
        if (dx > threshold) bits |= BIT_RIGHT;
        return bits;
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        if (!controlsHidden) {
            drawDpad(canvas);
            for (Circle circle : circles) drawCircle(canvas, circle);
            for (Rect rect : rects) drawRect(canvas, rect);
        }
        drawMenu(canvas);
    }

    private void drawMenu(Canvas canvas) {
        float radius = Math.min(menuRect.width(), menuRect.height()) * 0.3f;
        fillPaint.setColor(0x33000000);
        strokePaint.setColor(0x99FFFFFF);
        canvas.drawRoundRect(menuRect, radius, radius, fillPaint);
        canvas.drawRoundRect(menuRect, radius, radius, strokePaint);
        textPaint.setColor(0xE6FFFFFF);
        textPaint.setTextSize(menuRect.height() * 0.42f);
        canvas.drawText("MENU", menuRect.centerX(),
                menuRect.centerY() - (textPaint.ascent() + textPaint.descent()) / 2f, textPaint);
    }

    private void drawDpad(Canvas canvas) {
        fillPaint.setColor(0x33000000);
        strokePaint.setColor(0x99FFFFFF);
        canvas.drawCircle(dpadCx, dpadCy, dpadRadius, fillPaint);
        canvas.drawCircle(dpadCx, dpadCy, dpadRadius, strokePaint);

        textPaint.setTextSize(dpadRadius * 0.34f);
        drawDpadArrow(canvas, dpadCx, dpadCy - dpadRadius * 0.62f, "▲", BIT_UP);
        drawDpadArrow(canvas, dpadCx, dpadCy + dpadRadius * 0.62f, "▼", BIT_DOWN);
        drawDpadArrow(canvas, dpadCx - dpadRadius * 0.62f, dpadCy, "◀", BIT_LEFT);
        drawDpadArrow(canvas, dpadCx + dpadRadius * 0.62f, dpadCy, "▶", BIT_RIGHT);
    }

    private void drawDpadArrow(Canvas canvas, float x, float y, String label, int bit) {
        textPaint.setColor((buttons & bit) != 0 ? 0xFFFFE08A : 0xE6FFFFFF);
        canvas.drawText(label, x, y - (textPaint.ascent() + textPaint.descent()) / 2f, textPaint);
    }

    private void drawCircle(Canvas canvas, Circle circle) {
        boolean pressed = (buttons & circle.bit) != 0;
        fillPaint.setColor(pressed ? 0xCCE8B84A : 0x33000000);
        strokePaint.setColor(pressed ? 0xFFFFFFFF : 0x99FFFFFF);
        canvas.drawCircle(circle.cx, circle.cy, circle.radius, fillPaint);
        canvas.drawCircle(circle.cx, circle.cy, circle.radius, strokePaint);
        textPaint.setColor(pressed ? 0xFF101014 : 0xE6FFFFFF);
        textPaint.setTextSize(circle.radius * 0.95f);
        canvas.drawText(circle.label, circle.cx,
                circle.cy - (textPaint.ascent() + textPaint.descent()) / 2f, textPaint);
    }

    private void drawRect(Canvas canvas, Rect rect) {
        boolean pressed = (buttons & rect.bit) != 0;
        RectF r = rect.rect;
        float radius = Math.min(r.width(), r.height()) * 0.3f;
        fillPaint.setColor(pressed ? 0xCCE8B84A : 0x33000000);
        strokePaint.setColor(pressed ? 0xFFFFFFFF : 0x99FFFFFF);
        canvas.drawRoundRect(r, radius, radius, fillPaint);
        canvas.drawRoundRect(r, radius, radius, strokePaint);
        textPaint.setColor(pressed ? 0xFF101014 : 0xE6FFFFFF);
        textPaint.setTextSize(r.height() * 0.55f);
        canvas.drawText(rect.label, r.centerX(),
                r.centerY() - (textPaint.ascent() + textPaint.descent()) / 2f, textPaint);
    }

    private float dp(float value) {
        return value * getResources().getDisplayMetrics().density;
    }

    private static final class Circle {
        final float cx, cy, radius;
        final int bit;
        final String label;

        Circle(float cx, float cy, float radius, int bit, String label) {
            this.cx = cx;
            this.cy = cy;
            this.radius = radius;
            this.bit = bit;
            this.label = label;
        }
    }

    private static final class Rect {
        final RectF rect;
        final int bit;
        final String label;

        Rect(float left, float top, float right, float bottom, int bit, String label) {
            this.rect = new RectF(left, top, right, bottom);
            this.bit = bit;
            this.label = label;
        }

        boolean contains(float x, float y) {
            return rect.contains(x, y);
        }
    }
}
