package com.freelancer.android;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.MotionEvent;
import android.view.View;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

public final class MapView extends View {
    public interface OnCloseListener {
        void onClose();
    }

    private static final class MapItem {
        int objectIndex = -1;
        String type = "other";
        String name = "";
        String nickname = "";
        float x;
        float z;
    }

    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final float density;
    private final List<MapItem> items = new ArrayList<>();
    private final List<String[]> edges = new ArrayList<>();
    private final Map<String, MapItem> byNick = new HashMap<>();
    private final RectF closeRect = new RectF();
    private final RectF toggleRect = new RectF();

    private OnCloseListener closeListener;
    private int mode = 0;  // 0 = system, 1 = universe
    private String currentNick = "";
    private String systemNick = "";
    private String systemName = "";
    private float playerX, playerZ, fwdX, fwdZ = -1f;
    private float centerX, centerZ, halfSpan = 1000f;
    private String fittedKey = "";
    private float zoom = 1f;
    private float panX, panY;
    private int selectedObject = -1;
    private boolean dragging;
    private float downX, downY, lastX, lastY;
    private int activePointerId = -1;
    private float pinchDist, pinchFocusX, pinchFocusY, pinchZoomStart, pinchPanStartX, pinchPanStartY;

    public MapView(Context context) {
        super(context);
        density = getResources().getDisplayMetrics().density;
        paint.setStyle(Paint.Style.FILL);
        textPaint.setColor(Color.rgb(224, 232, 240));
        textPaint.setTextSize(12f * density);
        textPaint.setShadowLayer(2f * density, 0f, 0f, Color.BLACK);
        setBackgroundColor(Color.rgb(8, 18, 28));
    }

    public void setOnCloseListener(OnCloseListener listener) {
        closeListener = listener;
    }

    public void refreshReset() {
        fittedKey = "";
        zoom = 1f;
        panX = 0f;
        panY = 0f;
        selectedObject = -1;
        refresh();
    }

    public void refresh() {
        String data = MainActivity.nativeGetMapData(mode);
        parseData(data == null ? "" : data);
        invalidate();
    }

    private static float number(String text) {
        try {
            return Float.parseFloat(text.trim());
        } catch (Exception e) {
            return 0f;
        }
    }

    private void parseData(String data) {
        items.clear();
        edges.clear();
        byNick.clear();
        if (data.isEmpty()) return;
        String[] lines = data.split("\n");
        String key = mode == 0 ? "system" : "universe";
        if (mode == 0) {
            for (String line : lines) {
                String[] f = line.split("\\|", -1);
                if (f.length == 0) continue;
                if (f[0].equals("S") && f.length >= 7) {
                    systemNick = f[1];
                    systemName = f[2];
                    playerX = number(f[3]);
                    playerZ = number(f[4]);
                    fwdX = number(f[5]);
                    fwdZ = number(f[6]);
                    if (systemNick.isEmpty()) continue;
                    key = "system:" + systemNick + ":" + systemName;
                } else if (f[0].equals("O") && f.length >= 6) {
                    MapItem item = new MapItem();
                    item.objectIndex = (int) number(f[1]);
                    item.type = f[2];
                    item.x = number(f[3]);
                    item.z = number(f[4]);
                    item.name = f[5];
                    items.add(item);
                }
            }
        } else {
            for (String line : lines) {
                String[] f = line.split("\\|", -1);
                if (f.length == 0) continue;
                if (f[0].equals("U") && f.length >= 2) {
                    currentNick = f[1];
                } else if (f[0].equals("S") && f.length >= 5) {
                    MapItem item = new MapItem();
                    item.nickname = f[1];
                    item.name = f[2];
                    item.x = number(f[3]);
                    item.z = number(f[4]);
                    items.add(item);
                    byNick.put(item.nickname, item);
                } else if (f[0].equals("E") && f.length >= 3) {
                    edges.add(new String[]{f[1], f[2]});
                }
            }
        }
        if (!key.equals(fittedKey)) {
            fittedKey = key;
            zoom = 1f;
            panX = 0f;
            panY = 0f;
            selectedObject = -1;
            fitBounds(mode == 0);
        }
    }

    private void fitBounds(boolean includePlayer) {
        float minX = Float.MAX_VALUE, maxX = -Float.MAX_VALUE;
        float minZ = Float.MAX_VALUE, maxZ = -Float.MAX_VALUE;
        for (MapItem item : items) {
            minX = Math.min(minX, item.x);
            maxX = Math.max(maxX, item.x);
            minZ = Math.min(minZ, item.z);
            maxZ = Math.max(maxZ, item.z);
        }
        if (includePlayer) {
            minX = Math.min(minX, playerX);
            maxX = Math.max(maxX, playerX);
            minZ = Math.min(minZ, playerZ);
            maxZ = Math.max(maxZ, playerZ);
        }
        if (minX > maxX) {
            centerX = 0f;
            centerZ = 0f;
            halfSpan = 1000f;
            return;
        }
        centerX = (minX + maxX) * 0.5f;
        centerZ = (minZ + maxZ) * 0.5f;
        halfSpan = Math.max(1f, Math.max(maxX - minX, maxZ - minZ) * 0.5f);
    }

    private float baseScale() {
        return Math.min(getWidth(), getHeight()) * 0.40f / halfSpan;
    }

    private float scale() {
        return baseScale() * zoom;
    }

    private float screenX(float x) {
        return getWidth() * 0.5f + (x - centerX) * scale() + panX;
    }

    private float screenY(float z) {
        return getHeight() * 0.5f - (z - centerZ) * scale() + panY;
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        float w = getWidth(), h = getHeight();
        float bar = 44f * density;
        float margin = 8f * density;
        float buttonH = 32f * density;

        // Connections first.
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(1.5f * density);
        paint.setColor(Color.rgb(52, 88, 112));
        if (mode == 1) {
            for (String[] edge : edges) {
                MapItem a = byNick.get(edge[0]);
                MapItem b = byNick.get(edge[1]);
                if (a == null || b == null) continue;
                canvas.drawLine(screenX(a.x), screenY(a.z), screenX(b.x), screenY(b.z), paint);
            }
        }

        // Objects.
        paint.setStyle(Paint.Style.FILL);
        if (mode == 0) {
            for (MapItem item : items) {
                drawObject(canvas, item, screenX(item.x), screenY(item.z), 5f * density);
            }
            float px = screenX(playerX), py = screenY(playerZ);
            float len = 8f * density;
            float nx = fwdX, ny = -fwdZ;
            float nl = (float) Math.hypot(nx, ny);
            if (nl > 1e-5f) { nx /= nl; ny /= nl; } else { nx = 0f; ny = -1f; }
            float tipX = px + nx * len, tipY = py + ny * len;
            float lx = px - nx * len + (-ny) * len * 0.6f;
            float ly = py - ny * len + nx * len * 0.6f;
            float rx = px - nx * len - (-ny) * len * 0.6f;
            float ry = py - ny * len - nx * len * 0.6f;
            paint.setColor(Color.WHITE);
            android.graphics.Path arrow = new android.graphics.Path();
            arrow.moveTo(tipX, tipY);
            arrow.lineTo(lx, ly);
            arrow.lineTo(rx, ry);
            arrow.close();
            canvas.drawPath(arrow, paint);
        } else {
            for (MapItem item : items) {
                float x = screenX(item.x), y = screenY(item.z);
                boolean current = item.nickname.equals(currentNick);
                paint.setColor(current ? Color.rgb(255, 210, 77) : Color.rgb(120, 190, 235));
                canvas.drawCircle(x, y, (current ? 6f : 4.5f) * density, paint);
                textPaint.setColor(current ? Color.rgb(255, 225, 130) : textPaint.getColor());
                canvas.drawText(item.name, x + 7f * density, y + 4f * density, textPaint);
                textPaint.setColor(Color.rgb(224, 232, 240));
            }
        }

        // Selected object ring.
        if (mode == 0 && selectedObject >= 0) {
            for (MapItem item : items) {
                if (item.objectIndex == selectedObject) {
                    paint.setStyle(Paint.Style.STROKE);
                    paint.setStrokeWidth(2f * density);
                    paint.setColor(Color.rgb(255, 90, 74));
                    canvas.drawCircle(screenX(item.x), screenY(item.z), 12f * density, paint);
                    paint.setStyle(Paint.Style.FILL);
                }
            }
        }

        // Top bar + buttons.
        paint.setColor(Color.rgb(12, 26, 38));
        canvas.drawRect(0f, 0f, w, bar, paint);
        paint.setColor(Color.rgb(36, 72, 96));
        canvas.drawRect(0f, bar - density, w, bar, paint);
        textPaint.setColor(Color.WHITE);
        textPaint.setTextSize(15f * density);
        canvas.drawText(mode == 0 ? "SYSTEM: " + systemName : "UNIVERSE MAP",
                margin + 110f * density, 29f * density, textPaint);
        textPaint.setTextSize(12f * density);
        textPaint.setColor(Color.rgb(224, 232, 240));

        toggleRect.set(margin, (bar - buttonH) * 0.5f, margin + 96f * density, (bar + buttonH) * 0.5f);
        paint.setColor(Color.rgb(36, 72, 96));
        canvas.drawRect(toggleRect, paint);
        textPaint.setColor(Color.WHITE);
        canvas.drawText(mode == 0 ? "UNIVERSE" : "SYSTEM", toggleRect.left + 8f * density,
                toggleRect.centerY() + 4f * density, textPaint);

        closeRect.set(w - margin - 68f * density, (bar - buttonH) * 0.5f,
                w - margin, (bar + buttonH) * 0.5f);
        paint.setColor(Color.rgb(120, 40, 40));
        canvas.drawRect(closeRect, paint);
        textPaint.setColor(Color.WHITE);
        canvas.drawText("CLOSE", closeRect.left + 10f * density,
                closeRect.centerY() + 4f * density, textPaint);
        textPaint.setColor(Color.rgb(224, 232, 240));
        textPaint.setTextSize(12f * density);
    }

    private void drawObject(Canvas canvas, MapItem item, float x, float y, float r) {
        switch (item.type) {
            case "station":
                paint.setColor(Color.rgb(88, 200, 255));
                canvas.drawRect(x - r, y - r, x + r, y + r, paint);
                break;
            case "planet":
                paint.setColor(Color.rgb(124, 227, 139));
                canvas.drawCircle(x, y, r, paint);
                break;
            case "jump_gate":
                paint.setColor(Color.rgb(255, 210, 77));
                canvas.drawRect(x - r, y - r, x + r, y + r, paint);
                break;
            case "jump_hole":
                paint.setColor(Color.rgb(255, 159, 67));
                canvas.drawCircle(x, y, r, paint);
                break;
            case "star":
                paint.setColor(Color.rgb(255, 226, 138));
                canvas.drawCircle(x, y, r * 1.4f, paint);
                break;
            default:
                paint.setColor(Color.rgb(176, 184, 192));
                canvas.drawCircle(x, y, r * 0.8f, paint);
                break;
        }
        canvas.drawText(item.name, x + (r + 3f * density), y + 4f * density, textPaint);
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                dragging = false;
                activePointerId = event.getPointerId(0);
                downX = lastX = event.getX();
                downY = lastY = event.getY();
                return true;
            case MotionEvent.ACTION_POINTER_DOWN:
                if (event.getPointerCount() >= 2) {
                    dragging = true;
                    float dx = event.getX(0) - event.getX(1);
                    float dy = event.getY(0) - event.getY(1);
                    pinchDist = (float) Math.hypot(dx, dy);
                    pinchFocusX = (event.getX(0) + event.getX(1)) * 0.5f;
                    pinchFocusY = (event.getY(0) + event.getY(1)) * 0.5f;
                    pinchZoomStart = zoom;
                    pinchPanStartX = panX;
                    pinchPanStartY = panY;
                }
                return true;
            case MotionEvent.ACTION_MOVE:
                if (event.getPointerCount() >= 2 && pinchDist > 1f) {
                    float dx = event.getX(0) - event.getX(1);
                    float dy = event.getY(0) - event.getY(1);
                    float dist = (float) Math.hypot(dx, dy);
                    float focusX = (event.getX(0) + event.getX(1)) * 0.5f;
                    float focusY = (event.getY(0) + event.getY(1)) * 0.5f;
                    float newZoom = Math.max(0.3f, Math.min(8f, pinchZoomStart * dist / pinchDist));
                    float base = baseScale();
                    float startScale = base * pinchZoomStart;
                    float worldX = (pinchFocusX - getWidth() * 0.5f - pinchPanStartX) / startScale;
                    float worldY = (pinchFocusY - getHeight() * 0.5f - pinchPanStartY) / startScale;
                    zoom = newZoom;
                    float newScale = base * zoom;
                    panX = focusX - getWidth() * 0.5f - worldX * newScale;
                    panY = focusY - getHeight() * 0.5f - worldY * newScale;
                    invalidate();
                    return true;
                }
                int idx = event.findPointerIndex(activePointerId);
                if (idx < 0) idx = 0;
                float x = event.getX(idx), y = event.getY(idx);
                float slop = 8f * density;
                if (!dragging && Math.hypot(x - downX, y - downY) > slop) dragging = true;
                if (dragging) {
                    panX += x - lastX;
                    panY += y - lastY;
                    invalidate();
                }
                lastX = x;
                lastY = y;
                return true;
            case MotionEvent.ACTION_POINTER_UP:
            case MotionEvent.ACTION_UP: {
                if (!dragging && event.getPointerCount() == 1) {
                    float tapX = event.getX(), tapY = event.getY();
                    handleTap(tapX, tapY);
                }
                activePointerId = -1;
                return true;
            }
            case MotionEvent.ACTION_CANCEL:
                activePointerId = -1;
                return true;
            default:
                return super.onTouchEvent(event);
        }
    }

    private void handleTap(float x, float y) {
        if (closeRect.contains(x, y)) {
            if (closeListener != null) closeListener.onClose();
            return;
        }
        if (toggleRect.contains(x, y)) {
            mode = mode == 0 ? 1 : 0;
            refreshReset();
            return;
        }
        if (mode != 0) return;
        float best = 36f * density;
        int hit = -1;
        for (MapItem item : items) {
            float sx = screenX(item.x), sy = screenY(item.z);
            float d = (float) Math.hypot(sx - x, sy - y);
            if (d < best) {
                best = d;
                hit = item.objectIndex;
            }
        }
        if (hit >= 0) {
            selectedObject = hit;
            MainActivity.nativePlayUiSound();
            MainActivity.nativeMapSetTarget(hit);
            invalidate();
        }
    }
}
