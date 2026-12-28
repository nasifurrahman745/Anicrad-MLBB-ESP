package com.kopa.esp;

import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.res.ColorStateList;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Outline;
import android.graphics.Paint;
import android.graphics.PixelFormat;
import android.graphics.drawable.GradientDrawable;
import android.os.Build;
import android.os.IBinder;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewOutlineProvider;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.Switch;
import android.widget.TextView;

import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.Locale;

public class OverlayService extends Service {
    private WindowManager wm;
    private ESPCanvasView espView;
    private LinearLayout menuLayout;
    private FrameLayout floatIconContainer;
    private boolean menuAdded = false;

    public static volatile boolean showLine = true;
    public static volatile boolean showBox = true;
    public static volatile boolean showInfo = true;
    public static volatile float droneScale = 1.0f;

    private volatile boolean running = true;
    private volatile OutputStream socketOut = null;

    static class PlayerData {
        String name;
        int camp;
        int hp;
        int hpMax;
        float x;
        float y;
    }

    @Override
    public IBinder onBind(Intent intent) { return null; }

    @Override
    public void onCreate() {
        super.onCreate();
        wm = (WindowManager) getSystemService(WINDOW_SERVICE);
        setupESPCanvas();
        setupFloatingMenu();
        startSocketReader();
    }

    private void setupESPCanvas() {
        espView = new ESPCanvasView(this);
        WindowManager.LayoutParams params = new WindowManager.LayoutParams(
                WindowManager.LayoutParams.MATCH_PARENT,
                WindowManager.LayoutParams.MATCH_PARENT,
                WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE |
                        WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE |
                        WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN |
                        WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                PixelFormat.TRANSLUCENT
        );
        // Android 12+ Untrusted Touch ব্লক এড়াতে <= 0.80f রাখা জরুরি
        params.alpha = 0.79f;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            params.layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        }
        wm.addView(espView, params);
    }

    private void setupFloatingMenu() {
        floatIconContainer = new FrameLayout(this);
        floatIconContainer.setPadding(4, 4, 4, 4);
        GradientDrawable ringBg = new GradientDrawable();
        ringBg.setShape(GradientDrawable.OVAL);
        ringBg.setColor(Color.BLACK);
        ringBg.setStroke(3, Color.parseColor("#333333"));
        floatIconContainer.setBackground(ringBg);

        ImageView iconImg = new ImageView(this);
        iconImg.setImageResource(R.drawable.waguri_logo);
        iconImg.setScaleType(ImageView.ScaleType.CENTER_CROP);
        iconImg.setClipToOutline(true);
        iconImg.setOutlineProvider(new ViewOutlineProvider() {
            @Override
            public void getOutline(View view, Outline outline) {
                outline.setOval(0, 0, view.getWidth(), view.getHeight());
            }
        });
        floatIconContainer.addView(iconImg, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT
        ));

        WindowManager.LayoutParams iconParams = new WindowManager.LayoutParams(
                122, 122,
                WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE |
                        WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL,
                PixelFormat.TRANSLUCENT
        );
        iconParams.gravity = Gravity.TOP | Gravity.START;
        iconParams.x = 40;
        iconParams.y = 220;

        menuLayout = new LinearLayout(this);
        menuLayout.setOrientation(LinearLayout.VERTICAL);
        menuLayout.setPadding(36, 30, 36, 30);
        menuLayout.setClickable(true);

        GradientDrawable menuBg = new GradientDrawable();
        menuBg.setColor(Color.parseColor("#F2000000"));
        menuBg.setCornerRadius(28);
        menuBg.setStroke(2, Color.parseColor("#242424"));
        menuLayout.setBackground(menuBg);

        menuLayout.addView(createSwitch("ESP Line", true, v -> {
            showLine = v;
            if (espView != null) espView.postInvalidate();
        }));
        menuLayout.addView(createSwitch("ESP Box", true, v -> {
            showBox = v;
            if (espView != null) espView.postInvalidate();
        }));
        menuLayout.addView(createSwitch("HP & Name", true, v -> {
            showInfo = v;
            if (espView != null) espView.postInvalidate();
        }));

        View divider = new View(this);
        divider.setBackgroundColor(Color.parseColor("#1F1F1F"));
        LinearLayout.LayoutParams divParams = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 2);
        divParams.topMargin = 18;
        divParams.bottomMargin = 18;
        menuLayout.addView(divider, divParams);

        TextView droneLabel = new TextView(this);
        droneLabel.setText("Drone View  1.0x");
        droneLabel.setTextColor(Color.parseColor("#CCCCCC"));
        droneLabel.setTextSize(13);
        droneLabel.setPadding(0, 0, 0, 8);
        menuLayout.addView(droneLabel);

        SeekBar droneSlider = new SeekBar(this);
        droneSlider.setMax(15);
        droneSlider.setProgress(0);
        droneSlider.setProgressTintList(ColorStateList.valueOf(Color.WHITE));
        droneSlider.setThumbTintList(ColorStateList.valueOf(Color.WHITE));
        droneSlider.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar sb, int p, boolean u) {
                droneScale = 1.0f + (p * 0.1f);
                droneLabel.setText(String.format(Locale.US, "Drone View  %.1fx", droneScale));
                sendDroneScale(droneScale);
            }
            @Override public void onStartTrackingTouch(SeekBar sb) {}
            @Override public void onStopTrackingTouch(SeekBar sb) {}
        });
        menuLayout.addView(droneSlider);

        WindowManager.LayoutParams menuParams = new WindowManager.LayoutParams(
                510, WindowManager.LayoutParams.WRAP_CONTENT,
                WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE |
                        WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL,
                PixelFormat.TRANSLUCENT
        );
        menuParams.gravity = Gravity.TOP | Gravity.START;
        menuParams.x = 182;
        menuParams.y = 220;

        floatIconContainer.setOnTouchListener(new View.OnTouchListener() {
            int initX, initY;
            float touchX, touchY;
            boolean moved;
            @Override
            public boolean onTouch(View v, MotionEvent e) {
                switch (e.getAction()) {
                    case MotionEvent.ACTION_DOWN:
                        initX = iconParams.x;
                        initY = iconParams.y;
                        touchX = e.getRawX();
                        touchY = e.getRawY();
                        moved = false;
                        return true;
                    case MotionEvent.ACTION_MOVE:
                        int dx = (int) (e.getRawX() - touchX);
                        int dy = (int) (e.getRawY() - touchY);
                        if (Math.abs(dx) > 35 || Math.abs(dy) > 35) moved = true;
                        if (moved) {
                            iconParams.x = initX + dx;
                            iconParams.y = initY + dy;
                            wm.updateViewLayout(floatIconContainer, iconParams);
                        }
                        return true;
                    case MotionEvent.ACTION_UP:
                        if (!moved) {
                            if (menuAdded) {
                                try { wm.removeView(menuLayout); } catch (Exception ignored) {}
                                menuAdded = false;
                            } else {
                                menuParams.x = iconParams.x + 140;
                                menuParams.y = iconParams.y;
                                try {
                                    wm.addView(menuLayout, menuParams);
                                    menuAdded = true;
                                } catch (Exception ignored) {}
                            }
                        }
                        return true;
                }
                return false;
            }
        });

        wm.addView(floatIconContainer, iconParams);
    }

    private void sendDroneScale(float scale) {
        new Thread(() -> {
            try {
                OutputStream out = socketOut;
                if (out != null) {
                    String msg = String.format(Locale.US, "DRONE:%.2f\n", scale);
                    out.write(msg.getBytes(StandardCharsets.UTF_8));
                    out.flush();
                }
            } catch (Exception ignored) {}
        }).start();
    }

    private Switch createSwitch(String label, boolean def, java.util.function.Consumer<Boolean> cb) {
        Switch sw = new Switch(this);
        sw.setText(label);
        sw.setTextColor(Color.WHITE);
        sw.setTextSize(15);
        sw.setChecked(def);
        sw.setClickable(true);
        sw.setFocusable(false);
        sw.setPadding(0, 16, 0, 16);
        sw.setThumbTintList(ColorStateList.valueOf(Color.WHITE));
        sw.setTrackTintList(ColorStateList.valueOf(Color.parseColor("#3A3A3A")));
        sw.setOnCheckedChangeListener((b, checked) -> cb.accept(checked));
        return sw;
    }

    private void startSocketReader() {
        new Thread(() -> {
            while (running) {
                try (Socket socket = new Socket("127.0.0.1", 45678);
                     BufferedReader reader = new BufferedReader(new InputStreamReader(socket.getInputStream()))) {
                    socketOut = socket.getOutputStream();
                    sendDroneScale(droneScale);
                    String line;
                    while (running && (line = reader.readLine()) != null) {
                        List<PlayerData> parsed = new ArrayList<>();
                        if (!line.isEmpty()) {
                            String[] entries = line.split(";");
                            for (String entry : entries) {
                                if (entry.isEmpty()) continue;
                                String[] parts = entry.split(",");
                                if (parts.length >= 6) {
                                    try {
                                        PlayerData p = new PlayerData();
                                        p.name = parts[0];
                                        p.camp = Integer.parseInt(parts[1]);
                                        p.hp = Integer.parseInt(parts[2]);
                                        p.hpMax = Math.max(1, Integer.parseInt(parts[3]));
                                        p.x = Float.parseFloat(parts[4]);
                                        p.y = Float.parseFloat(parts[5]);
                                        parsed.add(p);
                                    } catch (NumberFormatException ignored) {}
                                }
                            }
                        }
                        espView.players = parsed;
                        espView.postInvalidate();
                    }
                } catch (Exception ignored) {
                    socketOut = null;
                    espView.players = Collections.emptyList();
                    espView.postInvalidate();
                    try { Thread.sleep(1000); } catch (InterruptedException ignored2) {}
                } finally {
                    socketOut = null;
                }
            }
        }).start();
    }

    @Override
    public void onDestroy() {
        running = false;
        if (espView != null) try { wm.removeView(espView); } catch (Exception ignored) {}
        if (floatIconContainer != null) try { wm.removeView(floatIconContainer); } catch (Exception ignored) {}
        if (menuAdded && menuLayout != null) {
            try { wm.removeView(menuLayout); } catch (Exception ignored) {}
            menuAdded = false;
        }
        super.onDestroy();
    }

    static class ESPCanvasView extends View {
        volatile List<PlayerData> players = Collections.emptyList();

        Paint linePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        Paint boxPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        Paint hpBgPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        Paint hpFillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        Paint textStrokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);

        public ESPCanvasView(Context ctx) {
            super(ctx);
            linePaint.setColor(Color.WHITE);
            linePaint.setStrokeWidth(4.5f);

            boxPaint.setColor(Color.WHITE);
            boxPaint.setStyle(Paint.Style.STROKE);
            boxPaint.setStrokeWidth(4.0f);

            hpBgPaint.setColor(Color.parseColor("#B0000000"));
            hpBgPaint.setStyle(Paint.Style.FILL);

            hpFillPaint.setColor(Color.WHITE);
            hpFillPaint.setStyle(Paint.Style.FILL);

            textPaint.setColor(Color.WHITE);
            textPaint.setTextSize(28f);
            textPaint.setTextAlign(Paint.Align.CENTER);
            textPaint.setFakeBoldText(true);

            textStrokePaint.setColor(Color.BLACK);
            textStrokePaint.setTextSize(28f);
            textStrokePaint.setTextAlign(Paint.Align.CENTER);
            textStrokePaint.setFakeBoldText(true);
            textStrokePaint.setStyle(Paint.Style.STROKE);
            textStrokePaint.setStrokeWidth(4.5f);
        }

        @Override
        protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            List<PlayerData> list = players;
            if (list == null || list.isEmpty()) return;

            float w = getWidth();
            float h = getHeight();
            float scaleX = w / 2400.0f;
            float scaleY = h / 1080.0f;

            float startX = w * 0.5f;
            float startY = 0f;

            for (PlayerData p : list) {
                float sx = p.x * scaleX;
                float sy = p.y * scaleY;

                if (sx < -200 || sx > w + 200 || sy < -200 || sy > h + 200) continue;

                float boxW = 72f;
                float boxH = 112f;
                float left = sx - boxW / 2f;
                float top = sy - boxH * 0.85f;
                float right = sx + boxW / 2f;
                float bottom = sy + boxH * 0.15f;

                if (showLine) {
                    canvas.drawLine(startX, startY, sx, top, linePaint);
                }

                if (showBox) {
                    canvas.drawRect(left, top, right, bottom, boxPaint);
                }

                if (showInfo) {
                    float barW = 88f;
                    float barH = 10f;
                    float barLeft = sx - barW / 2f;
                    float barTop = top - 20f;
                    float ratio = Math.max(0f, Math.min(1f, (float) p.hp / p.hpMax));

                    canvas.drawRect(barLeft - 1, barTop - 1, barLeft + barW + 1, barTop + barH + 1, hpBgPaint);
                    canvas.drawRect(barLeft, barTop, barLeft + (barW * ratio), barTop + barH, hpFillPaint);

                    String label = p.name + " [" + p.hp + "]";
                    float textY = barTop - 8f;
                    canvas.drawText(label, sx, textY, textStrokePaint);
                    canvas.drawText(label, sx, textY, textPaint);
                }
            }
        }
    }
}
