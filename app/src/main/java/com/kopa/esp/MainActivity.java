package com.kopa.esp;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Color;
import android.graphics.Outline;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Bundle;
import android.provider.Settings;
import android.view.Gravity;
import android.view.View;
import android.view.ViewOutlineProvider;
import android.view.Window;
import android.widget.Button;
import android.widget.ImageView;
import android.widget.LinearLayout;

public class MainActivity extends Activity {
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        // Pure AMOLED Status & Navigation Bar
        Window window = getWindow();
        window.setStatusBarColor(Color.BLACK);
        window.setNavigationBarColor(Color.BLACK);

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setGravity(Gravity.CENTER);
        root.setBackgroundColor(Color.BLACK);
        root.setPadding(70, 70, 70, 70);

        // Circular Waguri Logo
        ImageView logo = new ImageView(this);
        logo.setImageResource(R.drawable.waguri_logo);
        logo.setScaleType(ImageView.ScaleType.CENTER_CROP);
        LinearLayout.LayoutParams logoParams = new LinearLayout.LayoutParams(260, 260);
        logoParams.bottomMargin = 75;
        logo.setLayoutParams(logoParams);
        logo.setClipToOutline(true);
        logo.setOutlineProvider(new ViewOutlineProvider() {
            @Override
            public void getOutline(View view, Outline outline) {
                outline.setOval(0, 0, view.getWidth(), view.getHeight());
            }
        });
        root.addView(logo);

        // Minimal AMOLED Launch Button
        Button startBtn = new Button(this);
        startBtn.setText("LAUNCH");
        startBtn.setAllCaps(true);
        startBtn.setTextColor(Color.WHITE);
        startBtn.setTextSize(14);
        startBtn.setPadding(100, 34, 100, 34);

        GradientDrawable btnBg = new GradientDrawable();
        btnBg.setColor(Color.parseColor("#0D0D0D"));
        btnBg.setCornerRadius(60);
        btnBg.setStroke(2, Color.parseColor("#2A2A2A"));
        startBtn.setBackground(btnBg);

        startBtn.setOnClickListener(v -> {
            if (!Settings.canDrawOverlays(this)) {
                Intent intent = new Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION,
                        Uri.parse("package:" + getPackageName()));
                startActivity(intent);
            } else {
                startService(new Intent(this, OverlayService.class));
                finish();
            }
        });
        root.addView(startBtn);

        setContentView(root);
    }
}
