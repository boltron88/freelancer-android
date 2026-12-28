package com.freelancer.android;

import android.app.Activity;
import android.graphics.Color;
import android.graphics.Typeface;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.TextView;

public class MainActivity extends Activity implements SurfaceHolder.Callback {
    static {
        System.loadLibrary("freelancervk");
    }

    private SurfaceView surfaceView;
    private TextView overlay;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private long lastPollMs;
    private long lastFrames;

    private static final String RETAIL_DIR =
            "/storage/emulated/0/Download/Program Files (x86)/Microsoft Games/Freelancer";

    private final Runnable statusPoll = new Runnable() {
        @Override
        public void run() {
            String info = nativeGetGpuInfo();
            String scene = nativeGetSceneInfo();
            long frames = nativeGetFrameCount();
            long now = android.os.SystemClock.uptimeMillis();
            double fps = 0.0;
            if (lastPollMs > 0 && now > lastPollMs) {
                fps = (frames - lastFrames) * 1000.0 / (now - lastPollMs);
            }
            lastPollMs = now;
            lastFrames = frames;
            if (info == null || info.isEmpty()) {
                info = "Vulkan initializing...";
            }
            if (scene == null || scene.isEmpty()) {
                scene = "Scene loading...";
            }
            overlay.setText(info + "\n" + scene + "\nframes: " + frames
                    + String.format("  fps: %.1f", fps));
            handler.postDelayed(this, 500);
        }
    };

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

        String modelPath = getIntent().getStringExtra("model");
        String materialPath = getIntent().getStringExtra("materials");
        if (modelPath == null) {
            modelPath = RETAIL_DIR + "/DATA/SHIPS/BORDER_WORLD/BW_FIGHTER/bw_fighter.cmp";
        }
        if (materialPath == null) {
            materialPath = RETAIL_DIR + "/DATA/SHIPS/BORDER_WORLD/bw_ships.mat";
        }
        nativeSetAssetPaths(modelPath, materialPath);

        FrameLayout root = new FrameLayout(this);
        surfaceView = new SurfaceView(this);
        root.addView(surfaceView,
                new FrameLayout.LayoutParams(
                        FrameLayout.LayoutParams.MATCH_PARENT,
                        FrameLayout.LayoutParams.MATCH_PARENT));

        overlay = new TextView(this);
        overlay.setTextColor(Color.WHITE);
        overlay.setBackgroundColor(0x66000000);
        overlay.setTypeface(Typeface.MONOSPACE);
        overlay.setTextSize(12f);
        overlay.setPadding(24, 24, 24, 24);
        overlay.setText("Vulkan starting...");
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.TOP | Gravity.START);
        root.addView(overlay, lp);

        setContentView(root);
        surfaceView.getHolder().addCallback(this);
    }

    @Override
    protected void onResume() {
        super.onResume();
        handler.post(statusPoll);
    }

    @Override
    protected void onPause() {
        handler.removeCallbacks(statusPoll);
        super.onPause();
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        nativeSurfaceCreated(holder.getSurface(), surfaceView.getWidth(), surfaceView.getHeight());
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        nativeSurfaceChanged(width, height);
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        nativeSurfaceDestroyed();
    }

    private static native void nativeSurfaceCreated(Surface surface, int width, int height);
    private static native void nativeSurfaceChanged(int width, int height);
    private static native void nativeSurfaceDestroyed();
    private static native String nativeGetGpuInfo();
    private static native String nativeGetSceneInfo();
    private static native long nativeGetFrameCount();
    private static native void nativeSetAssetPaths(String modelPath, String materialPath);
}
