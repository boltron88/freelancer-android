package com.freelancer.android;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.database.Cursor;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.StatFs;
import android.provider.DocumentsContract;
import android.util.Log;
import android.view.Gravity;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.SeekBar;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

public class MainActivity extends Activity implements SurfaceHolder.Callback {
    static {
        System.loadLibrary("freelancervk");
    }

    private static final String TAG = "FLANDROID";
    private static final int REQUEST_PICK_TREE = 9001;
    private static final String[] REQUIRED_PATHS = {
            "DATA/initialworld.ini",
            "DATA/SHIPS/shiparch.ini",
            "EXE/freelancer.ini",
            "DATA/SHIPS/BORDER_WORLD/BW_FIGHTER/bw_fighter.cmp",
            "DATA/SHIPS/BORDER_WORLD/bw_ships.mat",
    };
    private static final String MODEL_VIRTUAL =
            "DATA/SHIPS/BORDER_WORLD/BW_FIGHTER/bw_fighter.cmp";
    private static final String MATERIAL_VIRTUAL =
            "DATA/SHIPS/BORDER_WORLD/bw_ships.mat";
    private static final long MIN_FREE_BYTES = 1024L * 1024 * 1024;

    private SurfaceView surfaceView;
    private TextView overlay;
    private Button importButton;
    private TargetMarkerView markerView;
    private MapView mapView;
    private Button targetButton;
    private Button mapButton;
    private Button dockButton;
    private Button fireButton;
    private Button audioMuteButton;
    private Button audioVolDownButton;
    private Button audioVolUpButton;
    private TextView combatView;
    private TextView deathOverlay;
    private float touchSteerX, touchSteerY, touchThrottle;
    private float padSteerX, padSteerY, padThrottle;
    private float dpadSteerX, dpadThrottle;
    private FrameLayout actionBar;
    private LinearLayout basePanel;
    private TextView baseInfoView;
    private TextView tradeSummary;
    private LinearLayout marketRows;
    private TextView missionInfoView;
    private LinearLayout missionRows;
    private TextView dealerInfoView;
    private LinearLayout dealerRows;
    private TextView campaignInfoView;
    private LinearLayout campaignActionsRow;
    private String campaignActionsCache = "";
    private FrameLayout dialogueOverlay;
    private TextView dialogueHeader;
    private TextView dialogueBody;
    private Button dialogueAccept;
    private Button dialogueDecline;
    private Button dialogueClose;
    private String dialogueCache = "";
    private TextView barInfoView;
    private LinearLayout barRows;
    private LinearLayout repRows;
    private int repVersion = -2;
    private int barVersion = -2;
    private int dealerMode = 0;
    private int dealerVersion = -2;
    private int missionVersion = -1;
    private int marketVersion = -1;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private long lastPollMs;
    private long lastFrames;
    private String lastLoggedTarget;
    private boolean renderActive;
    private boolean targetJumpable;
    private boolean targetLaneTransit;
    private boolean targetLaneEnter;
    private volatile boolean importing;
    private volatile boolean cancelRequested;
    private Uri treeUri;
    private FrameLayout rootLayout;
    private FrameLayout settingsOverlay;
    private FrameLayout pauseOverlay;
    private FrameLayout titleOverlay;
    private LinearLayout layoutEditBar;
    private LinearLayout settingsRows;
    private TextView settingsNoticeView;
    private boolean layoutEditMode = false;
    private boolean titleShowing = false;
    private boolean settingsOpenedFromPause = false;
    private float hudScale = 1.0f;
    private final java.util.Map<String, String> settingsMap = new java.util.HashMap<>();
    private final java.util.Map<String, TextView> settingValueViews = new java.util.HashMap<>();

    private final Runnable statusPoll = new Runnable() {
        @Override
        public void run() {
            if (!renderActive || importing) return;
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
            String flight = nativeGetFlightInfo();
            String combat = nativeGetCombatInfo();
            String target = nativeGetTargetInfo();
            if (target != null && !target.equals(lastLoggedTarget)) {
                lastLoggedTarget = target;
                Log.i(TAG, "target: " + target);
            }
            String death = nativeGetDeathInfo();
            int phase = nativeGetDockPhase();
            if (deathOverlay != null) {
                boolean dead = death != null && !death.isEmpty();
                if (dead) deathOverlay.setText(death);
                deathOverlay.setVisibility(dead ? View.VISIBLE : View.GONE);
                if (overlay != null) overlay.setVisibility(dead ? View.GONE : View.VISIBLE);
                if (actionBar != null) actionBar.setVisibility(dead ? View.GONE : View.VISIBLE);
            }
            if (combatView != null) {
                combatView.setText(combat == null ? "" : combat);
                combatView.setVisibility(phase == 2 ? View.GONE : View.VISIBLE);
            }
            if (fireButton != null) {
                fireButton.setEnabled(phase == 0);
            }
            if (markerView != null) markerView.setData(nativeGetTargetScreen());
            if (mapView != null && mapView.getVisibility() == View.VISIBLE) mapView.refresh();
            updateAudioButtons();
            if (basePanel != null) {
                boolean docked = phase == 2;
                if (docked && mapView != null && mapView.getVisibility() == View.VISIBLE) hideMap();
                basePanel.setVisibility(docked ? View.VISIBLE : View.GONE);
                overlay.setVisibility(docked ? View.GONE : View.VISIBLE);
                if (actionBar != null) actionBar.setVisibility(docked ? View.GONE : View.VISIBLE);
                if (importButton != null) importButton.setVisibility(docked ? View.GONE : View.VISIBLE);
                if (markerView != null) markerView.setVisibility(docked ? View.GONE : View.VISIBLE);
                if (docked) {
                    String base = nativeGetBaseInfo();
                    if (base != null && !base.equals(baseInfoView.getText().toString())) {
                        baseInfoView.setText(base);
                    }
                    refreshTradeUi();
                }
            }
            boolean jumpTarget = target != null && target.contains("Jumpable: YES");
            targetJumpable = jumpTarget;
            boolean jumpReady = jumpTarget && target.contains("inJumpRange=YES");
            boolean jumping = target != null && target.startsWith("Jumping ");
            boolean laneTransit = target != null && target.startsWith("Tradelane:");
            boolean laneEnter = target != null && target.contains("EnterLane=YES");
            targetLaneTransit = laneTransit;
            targetLaneEnter = laneEnter;
            if (targetButton != null) {
                targetButton.setEnabled(phase == 0 && !jumping && !laneTransit);
            }
            if (dockButton != null) {
                if (laneTransit) dockButton.setText("EXIT LANE");
                else if (laneEnter) dockButton.setText("ENTER LANE");
                else dockButton.setText(jumpTarget ? "JUMP" : "DOCK");
                dockButton.setEnabled(phase == 0 && !jumping &&
                        (laneTransit || laneEnter || !jumpTarget || jumpReady));
            }
            overlay.setText(info + "\n" + scene + "\n"
                    + (flight == null ? "" : flight + "\n")
                    + (target == null ? "" : target + "\n")
                    + "Touch: left drag steer, right drag throttle\n"
                    + "frames: " + frames
                    + String.format(Locale.US, "  fps: %.1f", fps));
            handler.postDelayed(this, 150);
        }
    };

    private static final class TargetMarkerView extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private float[] data = new float[5];

        TargetMarkerView(android.content.Context context) {
            super(context);
            paint.setColor(Color.rgb(90, 255, 140));
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(8f);
        }

        void setData(float[] values) {
            if (values != null && values.length == 5) data = values;
            invalidate();
        }

        float hudScale = 1.0f;

        void setHudScale(float scale) {
            hudScale = Math.max(0.5f, Math.min(1.5f, scale));
            invalidate();
        }

        @Override
        protected void onDraw(Canvas canvas) {
            if (data[0] < 0.5f || data[1] < 0.5f) return;
            float x = data[2] * getWidth();
            float y = data[3] * getHeight();
            float r = 120f * hudScale;
            float arm = 34f * hudScale;
            canvas.drawLine(x - r, y - r, x - r + arm, y - r, paint);
            canvas.drawLine(x - r, y - r, x - r, y - r + arm, paint);
            canvas.drawLine(x + r, y - r, x + r - arm, y - r, paint);
            canvas.drawLine(x + r, y - r, x + r, y - r + arm, paint);
            canvas.drawLine(x - r, y + r, x - r + arm, y + r, paint);
            canvas.drawLine(x - r, y + r, x - r, y + r - arm, paint);
            canvas.drawLine(x + r, y + r, x + r - arm, y + r, paint);
            canvas.drawLine(x + r, y + r, x + r, y + r - arm, paint);
        }
    }

    private static class Doc {
        String id;
        String name;
        boolean isDir;
    }

    private static class ImportCancelledException extends Exception {
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

        String extraModel = getIntent().getStringExtra("model");
        String extraMaterial = getIntent().getStringExtra("materials");
        if (getIntent().getBooleanExtra("devNearGate", false)) nativeSetDevNearGate();
        if (getIntent().getBooleanExtra("devNearLane", false)) nativeSetDevNearLane();
        File importedDir = new File(getFilesDir(), "imported");
        boolean hasImport = new File(importedDir, "DATA/initialworld.ini").isFile();
        boolean devOverride = extraModel != null && extraMaterial != null;

        FrameLayout root = new FrameLayout(this);
        root.setFitsSystemWindows(true);
        overlay = new TextView(this);
        overlay.setTextColor(Color.WHITE);
        overlay.setBackgroundColor(0x66000000);
        overlay.setTypeface(Typeface.MONOSPACE);
        overlay.setTextSize(12f);
        overlay.setPadding(24, 24, 24, 24);
        FrameLayout.LayoutParams overlayLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.TOP | Gravity.START);
        root.addView(overlay, overlayLp);

        importButton = new Button(this);
        importButton.setText("Import folder");
        FrameLayout.LayoutParams buttonLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM | Gravity.END);
        buttonLp.setMargins(24, 24, 48, 96);
        root.addView(importButton, buttonLp);
        importButton.setOnClickListener(v -> {
            if (importing) {
                cancelRequested = true;
                importButton.setEnabled(false);
                importButton.setText("Cancelling...");
            } else {
                Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
                intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION
                        | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
                startActivityForResult(intent, REQUEST_PICK_TREE);
            }
        });

        if (hasImport || devOverride) {
            renderActive = true;
            if (hasImport) {
                nativeSetImportRoot(importedDir.getAbsolutePath());
            }
            String modelPath = extraModel != null ? extraModel : MODEL_VIRTUAL;
            String materialPath = extraMaterial != null ? extraMaterial : MATERIAL_VIRTUAL;
            nativeSetAssetPaths(modelPath, materialPath);
            nativeSetSavePath(new File(getFilesDir(), "save.txt").getAbsolutePath());

            surfaceView = new SurfaceView(this);
            root.addView(surfaceView, 0,
                    new FrameLayout.LayoutParams(
                            FrameLayout.LayoutParams.MATCH_PARENT,
                            FrameLayout.LayoutParams.MATCH_PARENT));
            markerView = new TargetMarkerView(this);
            root.addView(markerView, 1, new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.MATCH_PARENT,
                    FrameLayout.LayoutParams.MATCH_PARENT));

            actionBar = new FrameLayout(this);
            fireButton = new Button(this);
            fireButton.setText("FIRE");
            fireButton.setTextColor(Color.rgb(255, 90, 70));
            fireButton.setOnTouchListener((v, event) -> {
                switch (event.getActionMasked()) {
                    case MotionEvent.ACTION_DOWN:
                        v.setPressed(true);
                        nativeSetFire(true);
                        return true;
                    case MotionEvent.ACTION_UP:
                        v.setPressed(false);
                        nativeSetFire(false);
                        v.performClick();
                        return true;
                    case MotionEvent.ACTION_CANCEL:
                        v.setPressed(false);
                        nativeSetFire(false);
                        return true;
                    default:
                        return false;
                }
            });
            targetButton = new Button(this);
            targetButton.setText("TARGET");
            targetButton.setOnClickListener(v -> {
                nativePlayUiSound();
                nativeCycleTarget();
            });
            mapButton = new Button(this);
            mapButton.setText("MAP");
            mapButton.setOnClickListener(v -> {
                nativePlayUiSound();
                showMap();
            });
            dockButton = new Button(this);
            dockButton.setText("DOCK");
            dockButton.setOnClickListener(v -> activateDockButton());
            actionBar.addView(fireButton);
            actionBar.addView(targetButton);
            actionBar.addView(mapButton);
            actionBar.addView(dockButton);
            FrameLayout.LayoutParams actionLp = new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.MATCH_PARENT,
                    FrameLayout.LayoutParams.MATCH_PARENT);
            root.addView(actionBar, actionLp);

            combatView = new TextView(this);
            combatView.setTextColor(Color.WHITE);
            combatView.setBackgroundColor(0x88000000);
            combatView.setTypeface(Typeface.MONOSPACE);
            combatView.setTextSize(18f);
            combatView.setPadding(24, 16, 24, 16);
            FrameLayout.LayoutParams combatLp = new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    Gravity.BOTTOM | Gravity.END);
            combatLp.setMargins(24, 24, 30, 185);
            root.addView(combatView, combatLp);

            deathOverlay = new TextView(this);
            deathOverlay.setTextColor(Color.rgb(255, 90, 70));
            deathOverlay.setBackgroundColor(0xE6000000);
            deathOverlay.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
            deathOverlay.setTextSize(24f);
            deathOverlay.setGravity(Gravity.CENTER);
            deathOverlay.setPadding(48, 48, 48, 48);
            deathOverlay.setVisibility(View.GONE);
            root.addView(deathOverlay, new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    Gravity.CENTER));

            basePanel = new LinearLayout(this);
            basePanel.setOrientation(LinearLayout.VERTICAL);
            basePanel.setGravity(Gravity.TOP);
            basePanel.setBackgroundColor(0xFF0B1622);
            basePanel.setPadding(40, 40, 40, 40);
            baseInfoView = new TextView(this);
            baseInfoView.setTextColor(Color.WHITE);
            baseInfoView.setTypeface(Typeface.MONOSPACE);
            baseInfoView.setTextSize(18f);
            basePanel.addView(baseInfoView);
            tradeSummary = new TextView(this);
            tradeSummary.setTextColor(Color.WHITE);
            tradeSummary.setTypeface(Typeface.MONOSPACE);
            tradeSummary.setTextSize(20f);
            tradeSummary.setPadding(0, 16, 0, 16);
            basePanel.addView(tradeSummary);
            ScrollView marketScroll = new ScrollView(this);
            LinearLayout scrollContent = new LinearLayout(this);
            scrollContent.setOrientation(LinearLayout.VERTICAL);
            LinearLayout dealerButtons = new LinearLayout(this);
            dealerButtons.setOrientation(LinearLayout.HORIZONTAL);
            Button shipDealerButton = new Button(this);
            shipDealerButton.setText("SHIP DEALER");
            shipDealerButton.setOnClickListener(v -> {
                nativePlayUiSound();
                dealerMode = dealerMode == 1 ? 0 : 1;
                dealerVersion = -1;
                refreshDealerUi();
            });
            Button equipDealerButton = new Button(this);
            equipDealerButton.setText("EQUIP DEALER");
            equipDealerButton.setOnClickListener(v -> {
                nativePlayUiSound();
                dealerMode = dealerMode == 2 ? 0 : 2;
                dealerVersion = -1;
                if (dealerMode == 2) {
                    String actions = nativeGetCampaignActions();
                    if (actions != null && actions.contains("EQUIP DEALER")) {
                        nativeCampaignAction(2);
                    }
                }
                refreshDealerUi();
                refreshTradeUi();
            });
            Button bribeButton = new Button(this);
            bribeButton.setText("BAR: BRIBE");
            bribeButton.setOnClickListener(v -> {
                nativePlayUiSound();
                nativeRequestBribe();
                refreshTradeUi();
            });
            Button repButton = new Button(this);
            repButton.setText("REPUTATION");
            repButton.setOnClickListener(v -> {
                nativePlayUiSound();
                if (repRows != null) {
                    repRows.setVisibility(repRows.getVisibility() == View.VISIBLE ? View.GONE : View.VISIBLE);
                }
                refreshTradeUi();
            });
            dealerButtons.addView(shipDealerButton);
            dealerButtons.addView(equipDealerButton);
            dealerButtons.addView(bribeButton);
            dealerButtons.addView(repButton);
            scrollContent.addView(dealerButtons);
            campaignInfoView = new TextView(this);
            campaignInfoView.setTextColor(Color.YELLOW);
            campaignInfoView.setTypeface(Typeface.MONOSPACE);
            campaignInfoView.setTextSize(14f);
            campaignInfoView.setPadding(0, 8, 0, 8);
            scrollContent.addView(campaignInfoView);
            campaignActionsRow = new LinearLayout(this);
            campaignActionsRow.setOrientation(LinearLayout.HORIZONTAL);
            campaignActionsRow.setVisibility(View.GONE);
            scrollContent.addView(campaignActionsRow);
            dealerInfoView = new TextView(this);
            dealerInfoView.setTextColor(Color.WHITE);
            dealerInfoView.setTypeface(Typeface.MONOSPACE);
            dealerInfoView.setTextSize(14f);
            dealerInfoView.setPadding(0, 8, 0, 8);
            scrollContent.addView(dealerInfoView);
            dealerRows = new LinearLayout(this);
            dealerRows.setOrientation(LinearLayout.VERTICAL);
            dealerRows.setVisibility(View.GONE);
            scrollContent.addView(dealerRows);
            barInfoView = new TextView(this);
            barInfoView.setTextColor(Color.WHITE);
            barInfoView.setTypeface(Typeface.MONOSPACE);
            barInfoView.setTextSize(14f);
            barInfoView.setPadding(0, 8, 0, 8);
            scrollContent.addView(barInfoView);
            barRows = new LinearLayout(this);
            barRows.setOrientation(LinearLayout.VERTICAL);
            scrollContent.addView(barRows);
            repRows = new LinearLayout(this);
            repRows.setOrientation(LinearLayout.VERTICAL);
            repRows.setVisibility(View.GONE);
            scrollContent.addView(repRows);
            missionInfoView = new TextView(this);
            missionInfoView.setTextColor(Color.WHITE);
            missionInfoView.setTypeface(Typeface.MONOSPACE);
            missionInfoView.setTextSize(16f);
            missionInfoView.setPadding(0, 8, 0, 8);
            scrollContent.addView(missionInfoView);
            missionRows = new LinearLayout(this);
            missionRows.setOrientation(LinearLayout.VERTICAL);
            scrollContent.addView(missionRows);
            marketRows = new LinearLayout(this);
            marketRows.setOrientation(LinearLayout.VERTICAL);
            scrollContent.addView(marketRows);
            marketScroll.addView(scrollContent);
            basePanel.addView(marketScroll, new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));
            Button launchButton = new Button(this);
            launchButton.setText("LAUNCH");
            launchButton.setOnClickListener(v -> {
                nativePlayUiSound();
                nativeRequestLaunch();
            });
            basePanel.addView(launchButton);
            basePanel.setVisibility(View.GONE);
            root.addView(basePanel, new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.MATCH_PARENT,
                    FrameLayout.LayoutParams.MATCH_PARENT));

            mapView = new MapView(this);
            mapView.setVisibility(View.GONE);
            mapView.setOnCloseListener(this::hideMap);
            root.addView(mapView, new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.MATCH_PARENT,
                    FrameLayout.LayoutParams.MATCH_PARENT));

            dialogueOverlay = new FrameLayout(this);
            dialogueOverlay.setBackgroundColor(0xCC000000);
            dialogueOverlay.setVisibility(View.GONE);
            LinearLayout card = new LinearLayout(this);
            card.setOrientation(LinearLayout.VERTICAL);
            card.setBackgroundColor(0xFF263238);
            card.setPadding(36, 28, 36, 28);
            dialogueHeader = new TextView(this);
            dialogueHeader.setTextColor(Color.YELLOW);
            dialogueHeader.setTextSize(16f);
            dialogueHeader.setTypeface(Typeface.DEFAULT_BOLD);
            card.addView(dialogueHeader);
            dialogueBody = new TextView(this);
            dialogueBody.setTextColor(Color.WHITE);
            dialogueBody.setTextSize(15f);
            dialogueBody.setPadding(0, 14, 0, 18);
            card.addView(dialogueBody);
            LinearLayout dialogueButtons = new LinearLayout(this);
            dialogueButtons.setOrientation(LinearLayout.HORIZONTAL);
            dialogueAccept = new Button(this);
            dialogueAccept.setText("ACCEPT");
            dialogueAccept.setOnClickListener(v -> {
                nativePlayUiSound();
                nativeCampaignAction(4);
                refreshTradeUi();
            });
            dialogueDecline = new Button(this);
            dialogueDecline.setText("DECLINE");
            dialogueDecline.setOnClickListener(v -> {
                nativePlayUiSound();
                nativeCampaignAction(5);
                refreshTradeUi();
            });
            dialogueClose = new Button(this);
            dialogueClose.setText("CLOSE");
            dialogueClose.setOnClickListener(v -> {
                nativePlayUiSound();
                nativeCampaignAction(3);
                refreshTradeUi();
            });
            dialogueButtons.addView(dialogueAccept);
            dialogueButtons.addView(dialogueDecline);
            dialogueButtons.addView(dialogueClose);
            card.addView(dialogueButtons);
            FrameLayout.LayoutParams cardParams = new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.MATCH_PARENT,
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    Gravity.CENTER);
            cardParams.setMargins(24, 24, 24, 24);
            dialogueOverlay.addView(card, cardParams);
            root.addView(dialogueOverlay, new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.MATCH_PARENT,
                    FrameLayout.LayoutParams.MATCH_PARENT));

            overlay.setText("Vulkan starting...");
            surfaceView.setOnTouchListener(new FlightTouchListener());
            rootLayout = root;
            setupOverlays(root);
            setContentView(root);
            surfaceView.getHolder().addCallback(this);
        } else {
            overlay.setText("No Freelancer data imported.\n\n"
                    + "Tap \"Import folder\" and select the folder where Freelancer is installed\n"
                    + "(the folder containing DATA and EXE).\n"
                    + "The ISO/installer folder cannot be imported directly.");
            setContentView(root);
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        Log.i(TAG, "onResume renderActive=" + renderActive);
        if (renderActive) {
            if (!titleShowing && pauseOverlay != null && pauseOverlay.getVisibility() != View.VISIBLE) {
                nativeSetAudioPaused(false);
            }
            handler.post(statusPoll);
        }
    }

    @Override
    public void onBackPressed() {
        if (renderActive) {
            if (settingsOverlay != null && settingsOverlay.getVisibility() == View.VISIBLE) {
                closeSettings();
            } else if (layoutEditBar != null && layoutEditBar.getVisibility() == View.VISIBLE) {
                exitLayoutEditor();
            } else if (pauseOverlay != null && pauseOverlay.getVisibility() == View.VISIBLE) {
                hidePauseMenu();
            } else if (titleShowing) {
                // stay on title stub
            } else {
                showPauseMenu();
            }
            return;
        }
        super.onBackPressed();
    }

    @Override
    protected void onPause() {
        Log.i(TAG, "onPause");
        if (renderActive) {
            nativeSetFire(false);
            nativeSetAudioPaused(true);
        }
        handler.removeCallbacks(statusPoll);
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        Log.i(TAG, "onDestroy");
        cancelRequested = true;
        handler.removeCallbacksAndMessages(null);
        super.onDestroy();
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != REQUEST_PICK_TREE || resultCode != RESULT_OK
                || data == null || data.getData() == null) {
            return;
        }
        treeUri = data.getData();
        try {
            getContentResolver().takePersistableUriPermission(
                    treeUri, Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (SecurityException e) {
            Log.w(TAG, "Could not persist SAF permission: " + e.getMessage());
        }
        startImport(treeUri);
    }

    private void startImport(Uri uri) {
        importing = true;
        cancelRequested = false;
        lastProgressMs = 0;
        importButton.setEnabled(true);
        importButton.setText("Cancel import");
        overlay.setText("Checking folder...");
        handler.removeCallbacks(statusPoll);

        new Thread(() -> runImport(uri), "saf-import").start();
    }

    private void runImport(Uri uri) {
        File filesDir = getFilesDir();
        File staging = new File(filesDir, "import-staging");
        File imported = new File(filesDir, "imported");
        File old = new File(filesDir, "import-old");
        long copiedFiles = 0;
        long copiedBytes = 0;
        try {
            String missing = validateSelection(uri);
            if (!missing.isEmpty()) {
                throw new IOException(missing);
            }
            long freeBytes = new StatFs(filesDir.getAbsolutePath()).getAvailableBytes();
            freeBytesForImport = freeBytes;
            Log.i(TAG, "Import free space: " + formatBytes(freeBytes));
            if (freeBytes < MIN_FREE_BYTES) {
                throw new IOException("Not enough free storage: need ~1 GB, available "
                        + formatBytes(freeBytes));
            }
            handler.post(() -> {
                if (importing && !isDestroyed()) {
                    overlay.setText("Importing...\nfree space: " + formatBytes(freeBytes)
                            + "\nfiles: 0\nbytes: 0.0 MB");
                }
            });
            deleteRecursively(staging);
            if (!staging.mkdirs()) {
                throw new IOException("Cannot create staging directory");
            }
            long[] stats = new long[2];
            String rootId = DocumentsContract.getTreeDocumentId(uri);
            copyChildren(uri, rootId, staging, stats);
            copiedFiles = stats[0];
            copiedBytes = stats[1];
            if (copiedFiles == 0) {
                throw new IOException("Selected folder contains no files");
            }
            long[] verified = new long[2];
            countTree(staging, verified);
            if (verified[0] != copiedFiles || verified[1] != copiedBytes) {
                throw new IOException("Staged file check failed: copied " + copiedFiles
                        + " files/" + copiedBytes + " bytes, found " + verified[0]
                        + " files/" + verified[1] + " bytes");
            }
            String error = nativeValidateImport(staging.getAbsolutePath());
            if (error != null && !error.isEmpty()) {
                throw new IOException("Validation failed: " + error);
            }
            deleteRecursively(old);
            if (imported.exists() && !imported.renameTo(old)) {
                throw new IOException("Cannot move previous import aside");
            }
            if (!staging.renameTo(imported)) {
                if (old.exists() && !old.renameTo(imported)) {
                    Log.e(TAG, "Failed to restore previous import after swap failure");
                }
                throw new IOException("Cannot move staged import into place");
            }
            deleteRecursively(old);
            final long finalFiles = copiedFiles;
            final long finalBytes = copiedBytes;
            handler.post(() -> {
                importing = false;
                cancelRequested = false;
                Log.i(TAG, "Import complete: " + finalFiles + " files, "
                        + finalBytes + " bytes");
                Toast.makeText(this, "Import complete: " + finalFiles + " files, "
                        + formatBytes(finalBytes), Toast.LENGTH_LONG).show();
                recreate();
            });
        } catch (ImportCancelledException e) {
            deleteRecursively(staging);
            finishImport(false, "Import cancelled. Previous data kept.");
        } catch (Exception e) {
            deleteRecursively(staging);
            Log.e(TAG, "Import failed: " + e.getMessage(), e);
            finishImport(true, "Import failed: " + e.getMessage());
        }
    }

    private void finishImport(boolean showDialog, String message) {
        handler.post(() -> {
            importing = false;
            cancelRequested = false;
            importButton.setEnabled(true);
            importButton.setText("Import folder");
            if (isDestroyed()) return;
            if (showDialog) {
                overlay.setText(message);
                new AlertDialog.Builder(this)
                        .setTitle("Import failed")
                        .setMessage(message)
                        .setPositiveButton("OK", null)
                        .show();
            } else {
                overlay.setText(message);
            }
            if (renderActive) handler.post(statusPoll);
        });
    }

    private String validateSelection(Uri uri) throws IOException, ImportCancelledException {
        String rootId = DocumentsContract.getTreeDocumentId(uri);
        List<String> missing = new ArrayList<>();
        for (String path : REQUIRED_PATHS) {
            if (cancelRequested) throw new ImportCancelledException();
            String[] segments = path.split("/");
            String current = rootId;
            boolean found = true;
            for (int i = 0; i < segments.length; i++) {
                if (cancelRequested) throw new ImportCancelledException();
                Doc match = null;
                for (Doc child : listChildren(uri, current)) {
                    if (child.name.equalsIgnoreCase(segments[i])) {
                        match = child;
                        break;
                    }
                }
                if (match == null || (i < segments.length - 1 && !match.isDir)) {
                    found = false;
                    break;
                }
                current = match.id;
            }
            if (!found) missing.add(path);
        }
        if (missing.isEmpty()) return "";
        StringBuilder message = new StringBuilder(
                "Not a valid Freelancer installation folder. Missing:\n");
        for (String path : missing) message.append(" - ").append(path).append('\n');
        if (looksLikeIsoFolder(uri, rootId)) {
            message.append("\nThis looks like the installer/ISO folder, which only contains "
                    + "CAB archives. Install or extract Freelancer first, then select the "
                    + "installed folder containing DATA and EXE.");
        }
        return message.toString();
    }

    private boolean looksLikeIsoFolder(Uri uri, String rootId) throws IOException {
        for (Doc child : listChildren(uri, rootId)) {
            String lower = child.name.toLowerCase(Locale.ROOT);
            if (lower.endsWith(".cab") || lower.contains("freelancer (usa)")
                    || lower.contains("freelancer_win_en_iso")) {
                return true;
            }
        }
        return false;
    }

    private List<Doc> listChildren(Uri uri, String parentId) throws IOException {
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(uri, parentId);
        String[] projection = {
                DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                DocumentsContract.Document.COLUMN_MIME_TYPE,
        };
        List<Doc> result = new ArrayList<>();
        try (Cursor cursor = getContentResolver().query(
                children, projection, null, null, null)) {
            if (cursor == null) throw new IOException("SAF query returned no cursor");
            int idCol = cursor.getColumnIndex(DocumentsContract.Document.COLUMN_DOCUMENT_ID);
            int nameCol = cursor.getColumnIndex(DocumentsContract.Document.COLUMN_DISPLAY_NAME);
            int typeCol = cursor.getColumnIndex(DocumentsContract.Document.COLUMN_MIME_TYPE);
            while (cursor.moveToNext()) {
                Doc doc = new Doc();
                doc.id = cursor.getString(idCol);
                doc.name = cursor.getString(nameCol);
                String mime = cursor.getString(typeCol);
                doc.isDir = DocumentsContract.Document.MIME_TYPE_DIR.equals(mime);
                if (doc.name == null) doc.name = "";
                result.add(doc);
            }
        }
        return result;
    }

    private void copyChildren(Uri uri, String parentId, File dstDir, long[] stats)
            throws IOException, ImportCancelledException {
        for (Doc child : listChildren(uri, parentId)) {
            if (cancelRequested) throw new ImportCancelledException();
            String name = child.name;
            if (name.isEmpty() || name.equals(".") || name.equals("..")
                    || name.indexOf('/') >= 0 || name.indexOf('\\') >= 0
                    || name.indexOf('\0') >= 0) {
                throw new IOException("Unsafe file name from provider: " + name);
            }
            File target = new File(dstDir, name);
            if (child.isDir) {
                if (!target.mkdirs() && !target.isDirectory()) {
                    throw new IOException("Cannot create directory " + target.getName());
                }
                copyChildren(uri, child.id, target, stats);
            } else {
                Uri docUri = DocumentsContract.buildDocumentUriUsingTree(uri, child.id);
                InputStream in = getContentResolver().openInputStream(docUri);
                if (in == null) throw new IOException("Cannot open " + child.name);
                try (InputStream input = in;
                     OutputStream output = new FileOutputStream(target)) {
                    byte[] buffer = new byte[64 * 1024];
                    int n;
                    while ((n = input.read(buffer)) != -1) {
                        if (cancelRequested) throw new ImportCancelledException();
                        output.write(buffer, 0, n);
                        stats[1] += n;
                        updateProgress(stats[0], stats[1]);
                    }
                }
                stats[0]++;
                updateProgress(stats[0], stats[1]);
            }
        }
    }

    private long lastProgressMs;
    private volatile long freeBytesForImport;

    private void updateProgress(long files, long bytes) {
        long now = android.os.SystemClock.uptimeMillis();
        if (now - lastProgressMs < 150) return;
        lastProgressMs = now;
        String text = "Importing...\nfree space: " + formatBytes(freeBytesForImport)
                + "\nfiles: " + files + "\nbytes: " + formatBytes(bytes);
        handler.post(() -> {
            if (importing && !isDestroyed()) overlay.setText(text);
        });
    }

    private static void countTree(File file, long[] out) {
        if (file.isDirectory()) {
            File[] children = file.listFiles();
            if (children != null) {
                for (File child : children) countTree(child, out);
            }
        } else if (file.isFile()) {
            out[0]++;
            out[1] += file.length();
        }
    }

    private static void deleteRecursively(File file) {
        if (file == null || !file.exists()) return;
        if (file.isDirectory()) {
            File[] children = file.listFiles();
            if (children != null) {
                for (File child : children) deleteRecursively(child);
            }
        }
        if (!file.delete()) Log.w(TAG, "Could not delete " + file.getAbsolutePath());
    }

    private static String formatBytes(long bytes) {
        return String.format(Locale.US, "%.1f MB", bytes / (1024.0 * 1024.0));
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        Log.i(TAG, "surfaceCreated " + surfaceView.getWidth() + "x" + surfaceView.getHeight());
        nativeSurfaceCreated(holder.getSurface(), surfaceView.getWidth(), surfaceView.getHeight());
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        Log.i(TAG, "surfaceChanged " + width + "x" + height);
        nativeSurfaceChanged(width, height);
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        Log.i(TAG, "surfaceDestroyed");
        nativeSurfaceDestroyed();
    }

    private final class FlightTouchListener implements android.view.View.OnTouchListener {
        private int steerId = -1;
        private int throttleId = -1;
        private float steerStartX;
        private float steerStartY;
        private float throttleStartY;

        @Override
        public boolean onTouch(android.view.View v, MotionEvent e) {
            int w = v.getWidth();
            int h = v.getHeight();
            int action = e.getActionMasked();
            int actionIndex = e.getActionIndex();
            if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
                int id = e.getPointerId(actionIndex);
                if (e.getX(actionIndex) > w * 0.68f && throttleId < 0) {
                    throttleId = id;
                    throttleStartY = e.getY(actionIndex);
                } else if (steerId < 0) {
                    steerId = id;
                    steerStartX = e.getX(actionIndex);
                    steerStartY = e.getY(actionIndex);
                }
            } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP
                    || action == MotionEvent.ACTION_CANCEL) {
                int id = e.getPointerId(actionIndex);
                if (action == MotionEvent.ACTION_CANCEL) {
                    steerId = -1;
                    throttleId = -1;
                } else {
                    if (id == steerId) steerId = -1;
                    if (id == throttleId) throttleId = -1;
                }
            }
            float steerX = 0f, steerY = 0f, throttle = 0f;
            for (int i = 0; i < e.getPointerCount(); ++i) {
                int id = e.getPointerId(i);
                if (id == steerId) {
                    steerX = clamp((e.getX(i) - steerStartX) / (w * 0.18f));
                    steerY = clamp((steerStartY - e.getY(i)) / (h * 0.22f));
                } else if (id == throttleId) {
                    throttle = clamp((throttleStartY - e.getY(i)) / (h * 0.25f));
                }
            }
            touchSteerX = steerX;
            touchSteerY = steerY;
            touchThrottle = throttle;
            applyFlightInput();
            return true;
        }

        private float clamp(float v) {
            return Math.max(-1f, Math.min(1f, v));
        }
    }

    private void activateDockButton() {
        nativePlayUiSound();
        if (targetLaneTransit || targetLaneEnter) nativeRequestTradelane();
        else if (targetJumpable) nativeRequestJump();
        else nativeRequestDock();
    }

    private float clampInput(float v) {
        return Math.max(-1f, Math.min(1f, v));
    }

    private static float deadzone(float v) {
        return Math.abs(v) < 0.12f ? 0f : v;
    }

    private void applyFlightInput() {
        nativeSetInput(clampInput(touchSteerX + padSteerX + dpadSteerX),
                clampInput(touchSteerY + padSteerY),
                clampInput(touchThrottle + padThrottle + dpadThrottle));
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (renderActive && (e.getSource() & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK) {
            padSteerX = deadzone(e.getAxisValue(MotionEvent.AXIS_X));
            padSteerY = -deadzone(e.getAxisValue(MotionEvent.AXIS_Y));
            float rt = e.getAxisValue(MotionEvent.AXIS_RTRIGGER);
            float rightY = deadzone(e.getAxisValue(MotionEvent.AXIS_RY));
            padThrottle = clampInput(rt + (-rightY));
            applyFlightInput();
            return true;
        }
        return super.dispatchGenericMotionEvent(e);
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        if (!renderActive) return super.dispatchKeyEvent(e);
        int code = e.getKeyCode();
        boolean down = e.getAction() == KeyEvent.ACTION_DOWN;
        if (e.getAction() == KeyEvent.ACTION_UP || down) {
            switch (code) {
                case KeyEvent.KEYCODE_BUTTON_A:
                case KeyEvent.KEYCODE_DPAD_CENTER:
                case KeyEvent.KEYCODE_ENTER:
                    nativeSetFire(down);
                    return true;
                case KeyEvent.KEYCODE_BUTTON_B:
                case KeyEvent.KEYCODE_BUTTON_R1:
                    if (down && e.getRepeatCount() == 0) nativeCycleTarget();
                    return true;
                case KeyEvent.KEYCODE_BUTTON_X:
                case KeyEvent.KEYCODE_BUTTON_L1:
                    if (down && e.getRepeatCount() == 0) activateDockButton();
                    return true;
                case KeyEvent.KEYCODE_BUTTON_Y:
                    if (down && e.getRepeatCount() == 0) {
                        if (mapView != null && mapView.getVisibility() == View.VISIBLE) hideMap();
                        else showMap();
                    }
                    return true;
                case KeyEvent.KEYCODE_DPAD_UP:
                    dpadThrottle = down ? 1f : 0f;
                    applyFlightInput();
                    return true;
                case KeyEvent.KEYCODE_DPAD_DOWN:
                    dpadThrottle = down ? -1f : 0f;
                    applyFlightInput();
                    return true;
                case KeyEvent.KEYCODE_DPAD_LEFT:
                    dpadSteerX = down ? -1f : 0f;
                    applyFlightInput();
                    return true;
                case KeyEvent.KEYCODE_DPAD_RIGHT:
                    dpadSteerX = down ? 1f : 0f;
                    applyFlightInput();
                    return true;
                default:
                    break;
            }
        }
        return super.dispatchKeyEvent(e);
    }

    private void refreshMissionUi() {
        if (missionInfoView == null) return;
        String summary = nativeGetMissionSummary();
        if (summary != null && !summary.equals(missionInfoView.getText().toString())) {
            missionInfoView.setText(summary);
        }
        int version = nativeGetMissionVersion();
        if (version == missionVersion) return;
        missionVersion = version;
        missionRows.removeAllViews();
        String data = nativeGetMissionData();
        if (data == null || data.isEmpty()) return;
        for (String line : data.split("\n")) {
            String[] f = line.split("\\|", -1);
            if (f.length < 4) continue;
            int index;
            try {
                index = Integer.parseInt(f[0]);
            } catch (NumberFormatException e) {
                continue;
            }
            LinearLayout row = new LinearLayout(this);
            row.setOrientation(LinearLayout.HORIZONTAL);
            row.setGravity(Gravity.CENTER_VERTICAL);
            TextView label = new TextView(this);
            label.setText(f[1] + "\n" + f[2] + "\nReward $" + f[3]);
            label.setTextColor(Color.WHITE);
            label.setTypeface(Typeface.MONOSPACE);
            label.setTextSize(14f);
            label.setPadding(0, 8, 8, 8);
            row.addView(label, new LinearLayout.LayoutParams(
                    0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
            if (f.length > 4 && !f[4].isEmpty()) {
                Button action = new Button(this);
                action.setText(f[4]);
                action.setTextSize(13f);
                action.setTextColor(Color.WHITE);
                action.setBackgroundColor(0xFF37474F);
                final int actionCode = Integer.parseInt(f[5]);
                final int rowIndex = index;
                action.setOnClickListener(v -> {
                    nativeMissionAction(actionCode, rowIndex);
                    refreshTradeUi();
                });
                row.addView(action);
            }
            missionRows.addView(row);
        }
    }

    private void refreshDealerUi() {
        if (dealerInfoView == null) return;
        String info = nativeGetDealerInfo();
        if (info != null && !info.equals(dealerInfoView.getText().toString())) {
            dealerInfoView.setText(info);
        }
        if (dealerRows == null) return;
        if (dealerMode == 0) {
            dealerRows.removeAllViews();
            dealerRows.setVisibility(View.GONE);
            dealerVersion = -2;
            return;
        }
        int version = nativeGetDealerVersion();
        if (version == dealerVersion) return;
        dealerVersion = version;
        dealerRows.removeAllViews();
        dealerRows.setVisibility(View.VISIBLE);
        String data = nativeGetDealerData(dealerMode - 1);
        if (data == null || data.isEmpty()) {
            TextView empty = new TextView(this);
            empty.setText("No dealer data for this base");
            empty.setTextColor(Color.WHITE);
            empty.setTextSize(15f);
            dealerRows.addView(empty);
            return;
        }
        for (String line : data.split("\n")) {
            String[] f = line.split("\\|", -1);
            if (f.length < 7) continue;
            int index;
            int actionCode;
            try {
                index = Integer.parseInt(f[0]);
                actionCode = Integer.parseInt(f[6]);
            } catch (NumberFormatException e) {
                continue;
            }
            boolean canBuy = "1".equals(f[4]);
            LinearLayout row = new LinearLayout(this);
            row.setOrientation(LinearLayout.HORIZONTAL);
            row.setGravity(Gravity.CENTER_VERTICAL);
            TextView label = new TextView(this);
            label.setText(f[1] + "  $" + f[3] + "\n" + f[2]);
            label.setTextColor(Color.WHITE);
            label.setTypeface(Typeface.MONOSPACE);
            label.setTextSize(13f);
            label.setPadding(0, 8, 8, 8);
            row.addView(label, new LinearLayout.LayoutParams(
                    0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
            Button button = new Button(this);
            button.setText(f[5]);
            button.setTextSize(13f);
            button.setTextColor(Color.WHITE);
            button.setBackgroundColor(0xFF37474F);
            button.setAlpha(canBuy ? 1f : 0.4f);
            button.setEnabled(canBuy);
            final int rowIndex = index;
            button.setOnClickListener(v -> {
                nativeDealerAction(actionCode, rowIndex);
                dealerVersion = -1;
                refreshDealerUi();
            });
            row.addView(button);
            dealerRows.addView(row);
        }
    }

    private void refreshReputationUi() {
        if (repRows == null || repRows.getVisibility() != View.VISIBLE) return;
        int version = nativeGetReputationVersion();
        if (version == repVersion) return;
        repVersion = version;
        repRows.removeAllViews();
        String data = nativeGetReputationData();
        if (data == null || data.isEmpty()) return;
        java.util.List<String[]> rows = new java.util.ArrayList<>();
        for (String line : data.split("\n")) {
            String[] f = line.split("\\|", -1);
            if (f.length >= 4) rows.add(f);
        }
        rows.sort((a, b) -> {
            try {
                return Float.compare(Float.parseFloat(b[3]), Float.parseFloat(a[3]));
            } catch (NumberFormatException e) {
                return 0;
            }
        });
        for (String[] f : rows) {
            float rep;
            try {
                rep = Float.parseFloat(f[3]);
            } catch (NumberFormatException e) {
                continue;
            }
            int filled = Math.max(0, Math.min(10,
                    Math.round((Math.max(-1f, Math.min(1f, rep)) + 1f) * 5f)));
            StringBuilder bar = new StringBuilder("[");
            for (int i = 0; i < 10; i++) bar.append(i < filled ? '#' : '.');
            bar.append("]");
            TextView row = new TextView(this);
            row.setText(f[1] + "  " + f[2] + "  " + String.format("%+.2f", rep) + "\n"
                    + bar + "  " + (f.length > 4 ? f[4] : ""));
            row.setTextColor(Color.WHITE);
            row.setTypeface(Typeface.MONOSPACE);
            row.setTextSize(13f);
            row.setPadding(0, 6, 0, 6);
            repRows.addView(row);
        }
    }

    private void refreshBarNpcsUi() {
        if (barRows == null) return;
        int version = nativeGetBarVersion();
        if (version == barVersion) return;
        barVersion = version;
        barRows.removeAllViews();
        String data = nativeGetBarNpcs();
        if (data == null || data.isEmpty()) return;
        for (String line : data.split("\u001e", -1)) {
            String[] f = line.split("\u001f", -1);
            if ("NOTICE".equals(f[0])) {
                TextView notice = new TextView(this);
                notice.setText(f.length > 1 ? f[1] : "");
                notice.setTextColor(0xFFFFD54F);
                notice.setTypeface(Typeface.MONOSPACE);
                notice.setTextSize(13f);
                notice.setPadding(0, 6, 0, 6);
                barRows.addView(notice);
                continue;
            }
            TextView npc = new TextView(this);
            StringBuilder sb = new StringBuilder();
            sb.append(f.length > 1 ? f[1] : f[0]).append(" - ").append(f.length > 2 ? f[2] : "");
            if (f.length > 3 && "1".equals(f[3])) {
                sb.append("\nMissions: ").append(f.length > 4 && !f[4].isEmpty() ? f[4] : "available");
            }
            String[] rumorAndBribes = (f.length > 5 ? f[5] : "").split("\u001d", -1);
            if (rumorAndBribes.length > 0 && !rumorAndBribes[0].isEmpty()) {
                sb.append("\n\"").append(rumorAndBribes[0]).append("\"");
            }
            npc.setText(sb.toString());
            npc.setTextColor(Color.WHITE);
            npc.setTypeface(Typeface.MONOSPACE);
            npc.setTextSize(13f);
            npc.setPadding(0, 8, 0, 2);
            barRows.addView(npc);
            for (int i = 1; i < rumorAndBribes.length; ++i) {
                String[] b = rumorAndBribes[i].split("\u001c", -1);
                if (b.length < 4) continue;
                if (!b[3].isEmpty()) {
                    TextView offer = new TextView(this);
                    offer.setText(b[3]);
                    offer.setTextColor(0xFFB0BEC5);
                    offer.setTypeface(Typeface.MONOSPACE);
                    offer.setTextSize(12f);
                    barRows.addView(offer);
                }
                Button bribe = new Button(this);
                bribe.setText("BRIBE " + b[1] + " ($" + b[2] + ")");
                bribe.setTextSize(12f);
                bribe.setTextColor(Color.WHITE);
                bribe.setBackgroundColor(0xFF37474F);
                final String faction = b[0];
                bribe.setOnClickListener(v -> {
                    nativePlayUiSound();
                    nativeRequestBribeFaction(faction);
                    refreshTradeUi();
                });
                barRows.addView(bribe);
            }
        }
    }

    private void refreshCampaignUi() {
        if (campaignActionsRow != null) {
            String actions = nativeGetCampaignActions();
            if (actions == null) actions = "";
            if (!actions.equals(campaignActionsCache)) {
                campaignActionsCache = actions;
                campaignActionsRow.removeAllViews();
                if (actions.isEmpty()) {
                    campaignActionsRow.setVisibility(View.GONE);
                } else {
                    campaignActionsRow.setVisibility(View.VISIBLE);
                    for (String line : actions.split("\n")) {
                        String[] parts = line.split("\\|", 2);
                        if (parts.length < 2) continue;
                        int code;
                        try {
                            code = Integer.parseInt(parts[0]);
                        } catch (NumberFormatException e) {
                            continue;
                        }
                        Button b = new Button(this);
                        b.setText(parts[1]);
                        b.setTextSize(12f);
                        b.setOnClickListener(v -> {
                            nativePlayUiSound();
                            if (code == 2) {
                                dealerMode = 2;
                                dealerVersion = -1;
                            }
                            nativeCampaignAction(code);
                            refreshTradeUi();
                        });
                        campaignActionsRow.addView(b);
                    }
                }
            }
        }
        if (dialogueOverlay == null) return;
        String dialogue = "";
        if (basePanel != null && basePanel.getVisibility() == View.VISIBLE) {
            dialogue = nativeGetCampaignDialogue();
        }
        if (dialogue == null) dialogue = "";
        if (dialogue.equals(dialogueCache)) return;
        dialogueCache = dialogue;
        if (dialogue.isEmpty()) {
            dialogueOverlay.setVisibility(View.GONE);
            return;
        }
        String[] f = dialogue.split("\\|", 4);
        if (f.length < 4) {
            dialogueOverlay.setVisibility(View.GONE);
            return;
        }
        String title = f[2];
        if (!f[1].isEmpty()) {
            title = f[1].toUpperCase(java.util.Locale.US) + " - " + title;
        }
        dialogueHeader.setText(title);
        dialogueBody.setText(f[3]);
        boolean isOffer = "offer".equals(f[0]);
        dialogueAccept.setVisibility(isOffer ? View.VISIBLE : View.GONE);
        dialogueDecline.setVisibility(isOffer ? View.VISIBLE : View.GONE);
        dialogueClose.setVisibility(isOffer ? View.GONE : View.VISIBLE);
        dialogueOverlay.setVisibility(View.VISIBLE);
    }

    private void refreshTradeUi() {
        refreshCampaignUi();
        refreshMissionUi();
        refreshDealerUi();
        refreshReputationUi();
        refreshBarNpcsUi();
        if (campaignInfoView != null) {
            String campaign = nativeGetCampaignInfo();
            if (campaign != null && !campaign.equals(campaignInfoView.getText().toString())) {
                campaignInfoView.setText(campaign);
            }
        }
        if (barInfoView != null) {
            String bar = nativeGetBarInfo();
            if (bar != null && !bar.equals(barInfoView.getText().toString())) {
                barInfoView.setText(bar);
            }
        }
        if (tradeSummary != null) {
            String summary = nativeGetTradeSummary();
            if (summary != null && !summary.equals(tradeSummary.getText().toString())) {
                tradeSummary.setText(summary);
            }
        }
        if (marketRows == null) return;
        int version = nativeGetMarketVersion();
        if (version == marketVersion) return;
        marketVersion = version;
        marketRows.removeAllViews();
        String data = nativeGetMarketData();
        if (data == null || data.isEmpty() || data.startsWith("No market")) {
            TextView empty = new TextView(this);
            empty.setText(data == null || data.isEmpty() ? "No market data" : data);
            empty.setTextColor(Color.WHITE);
            empty.setTextSize(16f);
            marketRows.addView(empty);
            return;
        }
        for (String line : data.split("\n")) {
            String[] f = line.split("\\|", -1);
            if (f.length < 7) continue;
            int index;
            int price;
            boolean canBuy;
            boolean canSell;
            int owned;
            try {
                index = Integer.parseInt(f[0]);
                price = Integer.parseInt(f[3]);
                canBuy = Integer.parseInt(f[4]) != 0;
                canSell = Integer.parseInt(f[5]) != 0;
                owned = Integer.parseInt(f[6]);
            } catch (NumberFormatException e) {
                continue;
            }
            LinearLayout row = new LinearLayout(this);
            row.setOrientation(LinearLayout.HORIZONTAL);
            row.setGravity(Gravity.CENTER_VERTICAL);
            TextView label = new TextView(this);
            label.setText(f[1] + " [" + f[2] + "]\n$" + price + "  owned " + owned);
            label.setTextColor(Color.WHITE);
            label.setTypeface(Typeface.MONOSPACE);
            label.setTextSize(14f);
            label.setPadding(0, 8, 8, 8);
            row.addView(label, new LinearLayout.LayoutParams(
                    0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
            Button buyButton = new Button(this);
            buyButton.setText("BUY");
            buyButton.setTextSize(13f);
            buyButton.setTextColor(Color.WHITE);
            buyButton.setBackgroundColor(0xFF37474F);
            buyButton.setAlpha(canBuy ? 1f : 0.4f);
            buyButton.setEnabled(canBuy);
            final int rowIndex = index;
            buyButton.setOnClickListener(v -> {
                nativeTrade(rowIndex, 1, true);
                refreshTradeUi();
            });
            row.addView(buyButton);
            Button sellButton = new Button(this);
            sellButton.setText("SELL");
            sellButton.setTextSize(13f);
            sellButton.setTextColor(Color.WHITE);
            sellButton.setBackgroundColor(0xFF37474F);
            sellButton.setAlpha(canSell && owned > 0 ? 1f : 0.4f);
            sellButton.setEnabled(canSell && owned > 0);
            sellButton.setOnClickListener(v -> {
                nativeTrade(rowIndex, 1, false);
                refreshTradeUi();
            });
            row.addView(sellButton);
            marketRows.addView(row);
        }
    }

    private void updateAudioButtons() {
        if (audioMuteButton == null) return;
        boolean muted = nativeGetAudioMuted();
        int pct = Math.round(nativeGetAudioVolume() * 100f);
        audioMuteButton.setText(muted ? "SOUND OFF" : "SOUND ON");
        audioVolDownButton.setText("VOL-");
        audioVolUpButton.setText("VOL+ " + pct + "%");
    }


    private void setupOverlays(FrameLayout root) {
        rootLayout = root;
        bindNormalButtons();
        reloadSettings();

        Button pauseButton = new Button(this);
        pauseButton.setText("II");
        pauseButton.setTextSize(14f);
        pauseButton.setOnClickListener(v -> showPauseMenu());
        FrameLayout.LayoutParams pauseLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.TOP | Gravity.END);
        pauseLp.setMargins(16, 16, 16, 16);
        root.addView(pauseButton, pauseLp);

        // Title overlay
        titleOverlay = new FrameLayout(this);
        titleOverlay.setBackgroundColor(0xDD050B12);
        LinearLayout titleBox = new LinearLayout(this);
        titleOverlay.setPadding(80, 80, 80, 80);
        titleOverlay.setBackgroundColor(0xDD050B12);
        titleBox.setOrientation(LinearLayout.VERTICAL);
        titleBox.setGravity(Gravity.CENTER);
        TextView titleText = new TextView(this);
        titleText.setText("FREELANCER ANDROID\n\nCampaign: M01A (written content)\n(Continue resumes the current scene; New Game resets the save\nand starts the campaign at Planet Manhattan.)");
        titleText.setTextColor(Color.WHITE);
        titleText.setTypeface(Typeface.MONOSPACE);
        titleText.setTextSize(20f);
        titleText.setGravity(Gravity.CENTER);
        titleBox.addView(titleText);
        Button continueBtn = new Button(this);
        continueBtn.setText("CONTINUE");
        continueBtn.setOnClickListener(v -> {
            nativePlayUiSound();
            hideTitle();
        });
        titleBox.addView(continueBtn);
        Button newGameBtn = new Button(this);
        newGameBtn.setText("NEW GAME");
        newGameBtn.setOnClickListener(v -> {
            nativePlayUiSound();
            new AlertDialog.Builder(this)
                    .setTitle("New Game")
                    .setMessage("Reset the save file and start a new M01A campaign at Planet Manhattan?\nSettings are preserved.")
                    .setNegativeButton("Cancel", null)
                    .setPositiveButton("RESET SAVE", (d, w) -> {
                        nativeResetNewGame();
                        hideTitle();
                    }).show();
        });
        titleBox.addView(newGameBtn);
        titleOverlay.addView(titleBox, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        root.addView(titleOverlay, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        // Pause overlay
        pauseOverlay = new FrameLayout(this);
        pauseOverlay.setBackgroundColor(0xCC050B12);
        pauseOverlay.setVisibility(View.GONE);
        LinearLayout pauseBox = new LinearLayout(this);
        pauseBox.setOrientation(LinearLayout.VERTICAL);
        pauseBox.setGravity(Gravity.CENTER);
        TextView pauseTitle = new TextView(this);
        pauseTitle.setText("PAUSED");
        pauseTitle.setTextColor(Color.WHITE);
        pauseTitle.setTypeface(Typeface.MONOSPACE);
        pauseTitle.setTextSize(28f);
        pauseTitle.setGravity(Gravity.CENTER);
        pauseBox.addView(pauseTitle);
        Button resumeBtn = new Button(this);
        resumeBtn.setText("RESUME");
        resumeBtn.setOnClickListener(v -> { nativePlayUiSound(); hidePauseMenu(); });
        pauseBox.addView(resumeBtn);
        Button settingsBtn = new Button(this);
        settingsBtn.setText("SETTINGS");
        settingsBtn.setOnClickListener(v -> { nativePlayUiSound(); openSettings(true); });
        pauseBox.addView(settingsBtn);
        Button quitTitleBtn = new Button(this);
        quitTitleBtn.setText("QUIT TO TITLE");
        quitTitleBtn.setOnClickListener(v -> {
            nativePlayUiSound();
            pauseOverlay.setVisibility(View.GONE);
            showTitle();
        });
        pauseBox.addView(quitTitleBtn);
        pauseOverlay.addView(pauseBox, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        root.addView(pauseOverlay, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        // Settings overlay
        settingsOverlay = new FrameLayout(this);
        settingsOverlay.setBackgroundColor(0xF20B1622);
        settingsOverlay.setVisibility(View.GONE);
        LinearLayout settingsBox = new LinearLayout(this);
        settingsBox.setOrientation(LinearLayout.VERTICAL);
        settingsBox.setPadding(32, 32, 32, 32);
        TextView settingsTitle = new TextView(this);
        settingsTitle.setText("SETTINGS");
        settingsTitle.setTextColor(Color.WHITE);
        settingsTitle.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
        settingsTitle.setTextSize(24f);
        settingsBox.addView(settingsTitle);
        settingsNoticeView = new TextView(this);
        settingsNoticeView.setTextColor(Color.rgb(255, 200, 90));
        settingsNoticeView.setTypeface(Typeface.MONOSPACE);
        settingsNoticeView.setTextSize(13f);
        settingsBox.addView(settingsNoticeView);
        ScrollView settingsScroll = new ScrollView(this);
        settingsRows = new LinearLayout(this);
        settingsRows.setOrientation(LinearLayout.VERTICAL);
        settingsScroll.addView(settingsRows);
        settingsBox.addView(settingsScroll, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));
        LinearLayout settingsButtons = new LinearLayout(this);
        settingsButtons.setOrientation(LinearLayout.HORIZONTAL);
        Button editLayoutBtn = new Button(this);
        editLayoutBtn.setText("EDIT TOUCH LAYOUT");
        editLayoutBtn.setOnClickListener(v -> { nativePlayUiSound(); enterLayoutEditor(); });
        settingsButtons.addView(editLayoutBtn);
        Button resetSettingsBtn = new Button(this);
        resetSettingsBtn.setText("RESET SETTINGS");
        resetSettingsBtn.setOnClickListener(v -> {
            nativePlayUiSound();
            new AlertDialog.Builder(this)
                    .setTitle("Reset settings")
                    .setMessage("Reset all settings to safe defaults?\nSaves are preserved.")
                    .setNegativeButton("Cancel", null)
                    .setPositiveButton("RESET", (d, w) -> {
                        nativeResetSettings();
                        reloadSettings();
                        buildSettingsRows();
                        settingsNoticeView.setText("Settings reset to safe defaults. Saves preserved.");
                    }).show();
        });
        settingsButtons.addView(resetSettingsBtn);
        Button settingsDoneBtn = new Button(this);
        settingsDoneBtn.setText("DONE");
        settingsDoneBtn.setOnClickListener(v -> { nativePlayUiSound(); closeSettings(); });
        settingsButtons.addView(settingsDoneBtn);
        settingsBox.addView(settingsButtons);
        settingsOverlay.addView(settingsBox, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        root.addView(settingsOverlay, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        // Touch layout edit bar
        layoutEditBar = new LinearLayout(this);
        layoutEditBar.setOrientation(LinearLayout.VERTICAL);
        layoutEditBar.setBackgroundColor(0xEE0B1622);
        layoutEditBar.setPadding(16, 16, 16, 16);
        layoutEditBar.setVisibility(View.GONE);
        LinearLayout editButtons = new LinearLayout(this);
        editButtons.setOrientation(LinearLayout.HORIZONTAL);
        Button editDoneBtn = new Button(this);
        editDoneBtn.setText("LAYOUT DONE");
        editDoneBtn.setOnClickListener(v -> { nativePlayUiSound(); exitLayoutEditor(); });
        editButtons.addView(editDoneBtn);
        Button handedBtn = new Button(this);
        handedBtn.setText("LEFT/RIGHT HANDED");
        handedBtn.setOnClickListener(v -> {
            nativePlayUiSound();
            boolean left = "1".equals(settingsMap.get("left_handed"));
            setSetting("left_handed", left ? "0" : "1");
        });
        editButtons.addView(handedBtn);
        layoutEditBar.addView(editButtons);
        TextView editHint = new TextView(this);
        editHint.setText("Drag a main button to move it; pinch it to resize. Changes save on release.");
        editHint.setTextColor(Color.WHITE);
        editHint.setTypeface(Typeface.MONOSPACE);
        editHint.setTextSize(13f);
        layoutEditBar.addView(editHint);
        root.addView(layoutEditBar, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.TOP));
        titleOverlay.bringToFront();
        settingsOverlay.bringToFront();
        layoutEditBar.bringToFront();
        showTitle();
        actionBar.post(this::applyTouchLayout);
    }

    private void bindNormalButtons() {
        fireButton.setOnTouchListener((v, event) -> {
            switch (event.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    v.setPressed(true);
                    nativeSetFire(true);
                    return true;
                case MotionEvent.ACTION_UP:
                    v.setPressed(false);
                    nativeSetFire(false);
                    v.performClick();
                    return true;
                case MotionEvent.ACTION_CANCEL:
                    v.setPressed(false);
                    nativeSetFire(false);
                    return true;
                default:
                    return false;
            }
        });
        targetButton.setOnClickListener(v -> { nativePlayUiSound(); nativeCycleTarget(); });
        mapButton.setOnClickListener(v -> { nativePlayUiSound(); showMap(); });
        dockButton.setOnClickListener(v -> activateDockButton());
    }

    private void bindEditButtons() {
        bindEditButton(fireButton, 0);
        bindEditButton(targetButton, 1);
        bindEditButton(mapButton, 2);
        bindEditButton(dockButton, 3);
    }

    private void bindEditButton(Button button, int index) {
        String kx = "btn" + index + "_x";
        String ky = "btn" + index + "_y";
        String ks = "btn" + index + "_size";
        final float[] start = new float[3];
        final float[] down = new float[2];
        final float[] startDist = new float[1];
        final boolean[] pinch = new boolean[1];
        button.setOnClickListener(null);
        button.setOnTouchListener((v, event) -> {
            switch (event.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    start[0] = parseSettingFloat(kx, 0.86f);
                    start[1] = parseSettingFloat(ky, 0.5f);
                    start[2] = parseSettingFloat(ks, 0.12f);
                    down[0] = event.getRawX();
                    down[1] = event.getRawY();
                    pinch[0] = false;
                    return true;
                case MotionEvent.ACTION_POINTER_DOWN:
                    if (event.getPointerCount() >= 2) {
                        startDist[0] = dist(event, 0, 1);
                        pinch[0] = true;
                    }
                    return true;
                case MotionEvent.ACTION_MOVE:
                    if (event.getPointerCount() >= 2) {
                        if (!pinch[0]) {
                            startDist[0] = dist(event, 0, 1);
                            pinch[0] = true;
                        }
                        float size = Math.max(0.08f, Math.min(0.28f,
                                start[2] * dist(event, 0, 1) / Math.max(1f, startDist[0])));
                        settingsMap.put(ks, String.format(Locale.US, "%.4f", size));
                        applyTouchLayout();
                    } else if (!pinch[0]) {
                        int w = Math.max(1, actionBar.getWidth());
                        int h = Math.max(1, actionBar.getHeight());
                        float x = Math.max(0.03f, Math.min(0.97f,
                                start[0] + (event.getRawX() - down[0]) / w));
                        float y = Math.max(0.04f, Math.min(0.96f,
                                start[1] + (event.getRawY() - down[1]) / h));
                        settingsMap.put(kx, String.format(Locale.US, "%.4f", x));
                        settingsMap.put(ky, String.format(Locale.US, "%.4f", y));
                        applyTouchLayout();
                    }
                    return true;
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    persistLayout(index);
                    return true;
                default:
                    return false;
            }
        });
    }

    private static float dist(MotionEvent e, int a, int b) {
        float dx = e.getX(a) - e.getX(b);
        float dy = e.getY(a) - e.getY(b);
        return (float) Math.hypot(dx, dy);
    }

    private void persistLayout(int index) {
        nativeSetSetting("btn" + index + "_x", settingsMap.getOrDefault("btn" + index + "_x", "0.86"));
        nativeSetSetting("btn" + index + "_y", settingsMap.getOrDefault("btn" + index + "_y", "0.5"));
        nativeSetSetting("btn" + index + "_size", settingsMap.getOrDefault("btn" + index + "_size", "0.12"));
        nativeSetSetting("layout_custom", "1");
        reloadSettings();
    }

    private void showTitle() {
        titleShowing = true;
        if (titleOverlay != null) titleOverlay.setVisibility(View.VISIBLE);
        nativeSetAudioPaused(true);
    }

    private void hideTitle() {
        titleShowing = false;
        if (titleOverlay != null) titleOverlay.setVisibility(View.GONE);
        if (pauseOverlay == null || pauseOverlay.getVisibility() != View.VISIBLE) {
            nativeSetAudioPaused(false);
        }
    }

    private void showPauseMenu() {
        if (titleOverlay != null && titleOverlay.getVisibility() == View.VISIBLE) return;
        nativeSetFire(false);
        nativeSetAudioPaused(true);
        if (pauseOverlay != null) {
            pauseOverlay.setVisibility(View.VISIBLE);
            pauseOverlay.bringToFront();
            layoutEditBar.bringToFront();
        }
    }

    private void hidePauseMenu() {
        if (pauseOverlay != null) pauseOverlay.setVisibility(View.GONE);
        nativeSetAudioPaused(false);
    }

    private void openSettings(boolean fromPause) {
        settingsOpenedFromPause = fromPause;
        if (fromPause && pauseOverlay != null) pauseOverlay.setVisibility(View.GONE);
        if (titleOverlay != null) titleOverlay.setVisibility(View.GONE);
        buildSettingsRows();
        settingsOverlay.setVisibility(View.VISIBLE);
        settingsOverlay.bringToFront();
        layoutEditBar.bringToFront();
        nativeSetAudioPaused(true);
    }

    private void closeSettings() {
        if (settingsOverlay != null) settingsOverlay.setVisibility(View.GONE);
        if (settingsOpenedFromPause) {
            if (pauseOverlay != null) {
                pauseOverlay.setVisibility(View.VISIBLE);
                pauseOverlay.bringToFront();
                layoutEditBar.bringToFront();
            }
        } else if (titleShowing) {
            if (titleOverlay != null) titleOverlay.setVisibility(View.VISIBLE);
        } else {
            nativeSetAudioPaused(false);
        }
    }

    private void enterLayoutEditor() {
        if (settingsOverlay != null) settingsOverlay.setVisibility(View.GONE);
        if (pauseOverlay != null) pauseOverlay.setVisibility(View.GONE);
        if (titleOverlay != null) titleOverlay.setVisibility(View.GONE);
        layoutEditMode = true;
        bindEditButtons();
        layoutEditBar.setVisibility(View.VISIBLE);
        layoutEditBar.bringToFront();
        actionBar.setVisibility(View.VISIBLE);
        applyTouchLayout();
    }

    private void exitLayoutEditor() {
        layoutEditMode = false;
        layoutEditBar.setVisibility(View.GONE);
        bindNormalButtons();
        reloadSettings();
        settingsOverlay.setVisibility(View.VISIBLE);
        settingsOverlay.bringToFront();
        layoutEditBar.bringToFront();
    }

    private void buildSettingsRows() {
        settingsRows.removeAllViews();
        settingValueViews.clear();
        String notice = nativeGetSettingsNotice();
        settingsNoticeView.setText(notice.isEmpty() ? "" : "Settings notice: " + notice);
        addSectionHeader("AUDIO");
        addSeekRow("Master volume", "master_volume", 0f, 1f, true);
        addSeekRow("Music volume", "music_volume", 0f, 1f, true);
        addSeekRow("SFX volume", "sfx_volume", 0f, 1f, true);
        addCheckRow("Mute all audio", "muted");
        addSectionHeader("GRAPHICS (live; no restart)");
        addSeekRow("Resolution scale", "render_scale", 0.5f, 1f, true);
        addCheckRow("MSAA 2x (safe default: off)", "msaa");
        addSeekRow("Starfield density", "star_density", 0f, 1f, true);
        addSectionHeader("HUD & CONTROLS");
        addSeekRow("HUD scale", "hud_scale", 0.5f, 1.5f, false);
        addSeekRow("Touch sensitivity", "touch_sensitivity", 0.25f, 2f, false);
        addSeekRow("Auto-aim assist strength", "aim_assist", 0f, 1f, true);
        addCheckRow("Invert Y", "invert_y");
        addSectionHeader("HANDEDNESS");
        addCheckRow("Left-handed preset", "left_handed");
        TextView mapping = new TextView(this);
        mapping.setText("Controller (fixed mapping, remap deferred):\nA=Fire  B/R1=Cycle target  X/L1=Dock/Launch  Y=Map\nLeft stick=Steer  RT/RY=Throttle  D-pad=Throttle + steer");
        mapping.setTextColor(Color.rgb(200, 220, 235));
        mapping.setTypeface(Typeface.MONOSPACE);
        mapping.setTextSize(13f);
        mapping.setPadding(0, 16, 0, 16);
        settingsRows.addView(mapping);
    }

    private void addSectionHeader(String title) {
        TextView tv = new TextView(this);
        tv.setText(title);
        tv.setTextColor(Color.rgb(120, 220, 255));
        tv.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
        tv.setTextSize(14f);
        tv.setPadding(0, 16, 0, 4);
        settingsRows.addView(tv);
    }

    private void addSeekRow(String label, String key, float min, float max, boolean pct) {
        float val = Math.max(min, Math.min(max, parseSettingFloat(key, min)));
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        TextView tv = new TextView(this);
        tv.setTextColor(Color.WHITE);
        tv.setTypeface(Typeface.MONOSPACE);
        tv.setTextSize(14f);
        settingValueViews.put(key, tv);
        updateSeekLabel(tv, label, val, pct);
        box.addView(tv);
        SeekBar seek = new SeekBar(this);
        seek.setMax(1000);
        seek.setProgress(Math.round((val - min) / (max - min) * 1000f));
        seek.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar sb, int progress, boolean fromUser) {
                float v = min + (max - min) * progress / 1000f;
                updateSeekLabel(tv, label, v, pct);
            }
            @Override public void onStartTrackingTouch(SeekBar sb) {}
            @Override public void onStopTrackingTouch(SeekBar sb) {
                float v = min + (max - min) * sb.getProgress() / 1000f;
                setSetting(key, String.format(Locale.US, "%.4f", v));
                float clamped = parseSettingFloat(key, v);
                updateSeekLabel(tv, label, clamped, pct);
            }
        });
        box.addView(seek);
        settingsRows.addView(box);
    }

    private static void updateSeekLabel(TextView tv, String label, float v, boolean pct) {
        tv.setText(pct ? String.format(Locale.US, "%s: %d%%", label, Math.round(v * 100f))
                : String.format(Locale.US, "%s: %.2fx", label, v));
    }

    private void addCheckRow(String label, String key) {
        CheckBox cb = new CheckBox(this);
        cb.setText(label);
        cb.setTextColor(Color.WHITE);
        cb.setTextSize(14f);
        cb.setChecked("1".equals(settingsMap.getOrDefault(key, "0")));
        cb.setOnCheckedChangeListener((b, checked) -> setSetting(key, checked ? "1" : "0"));
        settingsRows.addView(cb);
    }

    private float parseSettingFloat(String key, float fallback) {
        try {
            String v = settingsMap.get(key);
            return v == null ? fallback : Float.parseFloat(v);
        } catch (NumberFormatException e) {
            return fallback;
        }
    }

    private void reloadSettings() {
        String text = nativeGetSettings();
        settingsMap.clear();
        if (text != null) {
            for (String line : text.split("\n")) {
                int eq = line.indexOf('=');
                if (eq > 0) settingsMap.put(line.substring(0, eq), line.substring(eq + 1));
            }
        }
        hudScale = Math.max(0.5f, Math.min(1.5f, parseSettingFloat("hud_scale", 1f)));
        if (overlay != null) overlay.setTextSize(12f * hudScale);
        if (markerView != null) markerView.setHudScale(hudScale);
        applyTouchLayout();
    }

    private void setSetting(String key, String value) {
        boolean ok = nativeSetSetting(key, value);
        reloadSettings();
        if (!ok) {
            String notice = nativeGetSettingsNotice();
            if (settingsNoticeView != null) settingsNoticeView.setText("Settings repaired: " + notice);
            if (settingsRows != null && settingsRows.getChildCount() > 0) buildSettingsRows();
        }
        if (layoutEditBar != null && layoutEditBar.getVisibility() == View.VISIBLE) {
            // Keep touched layout buttons in place after a handedness change.
            applyTouchLayout();
        }
    }

    private void applyTouchLayout() {
        if (actionBar == null) return;
        int w = actionBar.getWidth();
        int h = actionBar.getHeight();
        if (w <= 0 || h <= 0) {
            actionBar.post(this::applyTouchLayout);
            return;
        }
        float minDim = Math.min(w, h);
        Button[] buttons = {fireButton, targetButton, mapButton, dockButton};
        for (int i = 0; i < buttons.length; ++i) {
            Button b = buttons[i];
            if (b == null) continue;
            float x = Math.max(0f, Math.min(1f, parseSettingFloat("btn" + i + "_x", 0.86f)));
            float y = Math.max(0f, Math.min(1f, parseSettingFloat("btn" + i + "_y", 0.5f)));
            float size = Math.max(0.08f, Math.min(0.28f,
                    parseSettingFloat("btn" + i + "_size", 0.12f)));
            int px = Math.max(72, Math.round(size * minDim));
            int left = Math.max(0, Math.min(w - px, Math.round(x * w - px / 2f)));
            int top = Math.max(0, Math.min(h - px, Math.round(y * h - px / 2f)));
            FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(px, px);
            lp.leftMargin = left;
            lp.topMargin = top;
            b.setLayoutParams(lp);
        }
    }

    private static native void nativeSurfaceCreated(Surface surface, int width, int height);
    private static native void nativeSurfaceChanged(int width, int height);
    private static native void nativeSurfaceDestroyed();
    private void showMap() {
        if (mapView == null) return;
        mapView.setVisibility(View.VISIBLE);
        mapView.refreshReset();
        nativeSetMapOpen(true);
    }

    private void hideMap() {
        if (mapView == null) return;
        mapView.setVisibility(View.GONE);
        nativeSetMapOpen(false);
    }

    private static native String nativeGetGpuInfo();
    private static native String nativeGetSceneInfo();
    private static native long nativeGetFrameCount();
    private static native void nativeSetAssetPaths(String modelPath, String materialPath);
    private static native void nativeSetInput(float steerX, float steerY, float throttle);
    private static native String nativeGetFlightInfo();
    private static native String nativeGetCombatInfo();
    private static native String nativeGetDeathInfo();
    private static native void nativeSetMapOpen(boolean open);
    public static native String nativeGetMapData(int mode);
    public static native void nativeMapSetTarget(int index);
    private static native void nativeSetFire(boolean held);
    private static native void nativeCycleTarget();
    private static native void nativeRequestDock();
    private static native void nativeRequestJump();
    private static native void nativeSetDevNearGate();
    private static native void nativeSetDevNearLane();
    private static native void nativeRequestTradelane();
    private static native void nativeRequestLaunch();
    private static native void nativeSetAudioPaused(boolean paused);
    private static native boolean nativeGetAudioMuted();
    private static native float nativeGetAudioVolume();
    private static native void nativeSetAudioMuted(boolean muted);
    private static native void nativeSetAudioVolume(float volume);
    public static native void nativePlayUiSound();
    private static native String nativeGetTargetInfo();
    private static native String nativeGetBaseInfo();
    private static native int nativeGetDockPhase();
    private static native float[] nativeGetTargetScreen();
    private static native void nativeSetImportRoot(String importRoot);
    private static native void nativeSetSavePath(String savePath);
    private static native int nativeGetMissionVersion();
    private static native String nativeGetCampaignInfo();
    private static native String nativeGetCampaignDialogue();
    private static native String nativeGetCampaignActions();
    private static native boolean nativeCampaignAction(int action);
    private static native String nativeGetMissionSummary();
    private static native String nativeGetMissionData();
    private static native void nativeMissionAction(int action, int index);
    private static native String nativeGetTradeSummary();
    private static native int nativeGetMarketVersion();
    private static native String nativeGetMarketData();
    private static native String nativeTrade(int index, int qty, boolean buy);
    private static native int nativeGetDealerVersion();
    private static native String nativeGetDealerInfo();
    private static native String nativeGetDealerData(int mode);
    private static native void nativeDealerAction(int action, int index);
    private static native String nativeGetBarInfo();
    private static native String nativeRequestBribe();
    private static native int nativeGetBarVersion();
    private static native String nativeGetBarNpcs();
    private static native String nativeRequestBribeFaction(String faction);
    private static native int nativeGetReputationVersion();
    private static native String nativeGetReputationData();
    private static native String nativeValidateImport(String rootPath);
    private static native String nativeGetSettings();
    private static native String nativeGetSettingsNotice();
    private static native boolean nativeSetSetting(String key, String value);
    private static native void nativeResetSettings();
    private static native void nativeResetNewGame();
}
