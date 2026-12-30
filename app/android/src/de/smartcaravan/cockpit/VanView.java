package de.smartcaravan.cockpit;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.view.View;

/** Der Wohnwagen: als Uebersicht mit Werten oder geneigt als Wasserwaage. */
final class VanView extends View {
    static final int OVERVIEW = 0, REAR = 1, SIDE = 2;

    private final int mode;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final ValueAnimator tilt = new ValueAnimator();
    private float angle;
    private String solar, water, gas, inside, outside, battery;
    private float waterFill, gasFill;

    VanView(Context context, int mode) {
        super(context);
        this.mode = mode;
        tilt.setDuration(450);
        tilt.addUpdateListener(a -> {
            angle = (float) a.getAnimatedValue();
            invalidate();
        });
    }

    /** null blendet eine Angabe aus; Fuellstaende von 0 bis 100. */
    void values(String solar, String water, double waterPercent, String gas, double gasPercent,
                String inside, String outside, String battery) {
        this.solar = solar;
        this.water = water;
        this.gas = gas;
        this.inside = inside;
        this.outside = outside;
        this.battery = battery;
        waterFill = fill(waterPercent);
        gasFill = fill(gasPercent);
        setContentDescription(L.t("Wohnwagen.") + say(L.t("Solar"), solar) + say(L.t("Wasser"), water)
                + say(L.t("Gas"), gas) + say(L.t("Innen"), inside) + say(L.t("Außen"), outside)
                + say(L.t("Batterie"), battery));
        invalidate();
    }

    private static String say(String name, String value) {
        return value == null ? "" : " " + L.t(name) + " " + value + ".";
    }

    private static float fill(double percent) {
        return Double.isNaN(percent) ? 0 : (float) Math.max(0, Math.min(100, percent)) / 100f;
    }

    /** Neigung in Grad der Zeichnung; bewegt sich vom aktuellen Stand aus weiter. */
    void tiltTo(float degrees) {
        float target = Math.max(-10, Math.min(10, degrees));
        tilt.cancel();
        tilt.setFloatValues(angle, target);
        tilt.start();
    }

    @Override
    protected void onMeasure(int widthSpec, int heightSpec) {
        int width = MeasureSpec.getSize(widthSpec);
        float ratio = mode == OVERVIEW ? 190f / 300f : 110f / 300f;
        setMeasuredDimension(width, Math.round(width * ratio));
    }

    private int color(int id) {
        return getContext().getColor(id);
    }

    private void shape(Canvas canvas, Path path, int fill) {
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(fill);
        canvas.drawPath(path, paint);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(3);
        paint.setStrokeJoin(Paint.Join.ROUND);
        paint.setColor(color(R.color.text));
        canvas.drawPath(path, paint);
    }

    private void box(Canvas canvas, float l, float t, float r, float b, float radius, int fill) {
        Path path = new Path();
        path.addRoundRect(new RectF(l, t, r, b), radius, radius, Path.Direction.CW);
        shape(canvas, path, fill);
    }

    private void wheel(Canvas canvas, float x, float y, float r) {
        Path path = new Path();
        path.addCircle(x, y, r, Path.Direction.CW);
        shape(canvas, path, color(R.color.surface));
    }

    private void line(Canvas canvas, float x1, float y1, float x2, float y2, int stroke) {
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(3);
        paint.setStrokeCap(Paint.Cap.ROUND);
        paint.setColor(stroke);
        canvas.drawLine(x1, y1, x2, y2, paint);
    }

    private void text(Canvas canvas, String value, float x, float y, boolean big, Paint.Align align) {
        if (value == null) return;
        paint.setStyle(Paint.Style.FILL);
        paint.setTextAlign(align);
        paint.setTextSize(big ? 17 : 11);
        paint.setTypeface(big ? Typeface.create("sans-serif-medium", Typeface.NORMAL) : Typeface.DEFAULT);
        paint.setColor(color(big ? R.color.text : R.color.muted));
        canvas.drawText(value, x, y, paint);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        float unit = getWidth() / 300f;
        canvas.scale(unit, unit);
        if (mode == OVERVIEW) overview(canvas);
        else level(canvas);
    }

    private static Path body() {
        Path path = new Path();
        path.moveTo(30, 140);
        path.lineTo(30, 95);
        path.cubicTo(30, 60, 62, 48, 100, 48);
        path.lineTo(185, 48);
        path.cubicTo(228, 48, 246, 82, 246, 115);
        path.lineTo(246, 140);
        path.close();
        return path;
    }

    private void overview(Canvas canvas) {
        shape(canvas, body(), color(R.color.soft));
        line(canvas, 246, 140, 282, 140, color(R.color.text));
        if (solar != null) box(canvas, 105, 41, 175, 48, 3, color(R.color.tint_text));
        wheel(canvas, 112, 142, 17);
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(color(R.color.tint_text));
        if (water != null) {
            canvas.drawRect(150, 132 - 28 * waterFill, 194, 132, paint);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(2);
            paint.setColor(color(R.color.text));
            canvas.drawRoundRect(150, 104, 194, 132, 3, 3, paint);
        }
        if (gas != null) {
            box(canvas, 255, 112, 272, 139, 6, color(R.color.surface));
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(color(R.color.tint_text));
            canvas.drawRect(257, 137 - 23 * gasFill, 270, 137, paint);
        }
        if (solar != null) {
            text(canvas, L.t("Solar"), 140, 14, false, Paint.Align.CENTER);
            text(canvas, solar, 140, 33, true, Paint.Align.CENTER);
        }
        if (water != null) {
            text(canvas, water, 172, 85, true, Paint.Align.CENTER);
            text(canvas, L.t("Wasser"), 172, 99, false, Paint.Align.CENTER);
        }
        if (gas != null) {
            text(canvas, gas, 270, 86, true, Paint.Align.CENTER);
            text(canvas, L.t("Gas"), 270, 100, false, Paint.Align.CENTER);
        }
        if (inside != null) {
            text(canvas, inside, 80, 86, true, Paint.Align.CENTER);
            text(canvas, L.t("Innen"), 80, 100, false, Paint.Align.CENTER);
        }
        if (outside != null) text(canvas, L.t("Außen") + " " + outside, 22, 180, false, Paint.Align.LEFT);
        if (battery != null) text(canvas, L.t("Batterie") + " " + battery, 282, 180, false, Paint.Align.RIGHT);
    }

    private void level(Canvas canvas) {
        line(canvas, 25, 100, 275, 100, color(R.color.line));
        canvas.save();
        canvas.rotate(angle, 150, 84);
        if (mode == REAR) {
            box(canvas, 98, 18, 202, 82, 18, color(R.color.soft));
            box(canvas, 102, 78, 118, 96, 4, color(R.color.text));
            box(canvas, 182, 78, 198, 96, 4, color(R.color.text));
        } else {
            canvas.translate(30, -56);
            canvas.scale(0.8f, 0.8f, 138, 140);
            shape(canvas, body(), color(R.color.soft));
            line(canvas, 246, 140, 290, 140, color(R.color.text));
            wheel(canvas, 120, 142, 15);
        }
        canvas.restore();
    }
}
