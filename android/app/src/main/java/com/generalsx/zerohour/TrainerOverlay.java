package com.generalsx.zerohour;

import android.app.Activity;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Build;
import android.util.TypedValue;
import android.view.DisplayCutout;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.RelativeLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.util.ArrayList;
import java.util.List;

// GeneralsX @feature trainer Floating single-player trainer overlay attached to GeneralsZHActivity.
// Shows a draggable pill button only while a single-player / skirmish / challenge game is active
// (GXSinglePlayerCheat::menuAvailable()). All actions forward MSG_GX_SINGLE_PLAYER_CHEAT via JNI.
// All methods run on the UI thread.
final class TrainerOverlay {

    // Keep exact values in sync with Core/GameEngine/Include/GameLogic/GXSinglePlayerCheat.h.
    static final int CHEAT_ADD_CASH               = 0;
    static final int CHEAT_TOGGLE_INSTANT_BUILD   = 1;
    static final int CHEAT_REVEAL_MAP             = 2;
    static final int CHEAT_ADD_GENERAL_POINT      = 3;
    static final int CHEAT_ADD_CASH_50K           = 4;
    static final int CHEAT_TOGGLE_FREE_BUILD      = 5;
    static final int CHEAT_TOGGLE_IGNORE_PREREQS  = 6;
    static final int CHEAT_TOGGLE_UNLIMITED_POWER = 7;
    static final int CHEAT_TOGGLE_GOD_MODE        = 8;
    static final int CHEAT_TOGGLE_NO_COOLDOWN     = 9;
    static final int CHEAT_HEAL_ALL_UNITS         = 10;
    static final int CHEAT_MAX_VETERANCY_SELECTED = 11;
    static final int CHEAT_KILL_SELECTED          = 12;
    static final int CHEAT_UNLOCK_ALL_SCIENCES    = 13;
    static final int CHEAT_ADD_GENERAL_POINTS_5   = 14;
    static final int CHEAT_KILL_ALL_ENEMIES       = 15;

    static final int MASK_INSTANT_BUILD   = 1 << 0;
    static final int MASK_FREE_BUILD      = 1 << 1;
    static final int MASK_IGNORE_PREREQS  = 1 << 2;
    static final int MASK_UNLIMITED_POWER = 1 << 3;
    static final int MASK_GOD_MODE        = 1 << 4;
    static final int MASK_NO_COOLDOWN     = 1 << 5;

    private static final int COLOR_GOLD         = 0xFFFFB901;
    private static final int COLOR_BG_FAB       = 0xCC101418;
    private static final int COLOR_BG_PANEL     = 0xF0141920;
    private static final int COLOR_BG_BACKDROP  = 0x80000000;
    private static final int COLOR_BTN_NORMAL   = 0xFF232A34;
    private static final int COLOR_BTN_STROKE   = 0xFF4C5664;
    private static final int COLOR_BTN_ACTIVE   = 0xFF1F4E2E;
    private static final int COLOR_BTN_DANGER   = 0xFF4A2024;
    private static final int COLOR_DANGER_EDGE  = 0xFFD9534F;
    private static final int COLOR_ACTIVE_EDGE  = 0xFF4CD964;
    private static final int COLOR_TEXT_MAIN    = 0xFFF2F4F7;
    private static final int COLOR_TEXT_SECTION = 0xFFFFC93C;
    private static final int COLOR_TEXT_ACTIVE  = 0xFF9BFFAE;

    interface Listener {
        void onCheatTriggered(int cheatId);
    }

    private static final class ToggleEntry {
        final TextView view;
        final int maskBit;
        final int labelRes;

        ToggleEntry(TextView view, int maskBit, int labelRes) {
            this.view = view;
            this.maskBit = maskBit;
            this.labelRes = labelRes;
        }
    }

    private final Activity activity;
    private final ViewGroup parent;
    private final Listener listener;
    private final Runnable restoreGameFocus;
    private final int touchSlop;

    private TextView fab;
    private FrameLayout backdrop;
    private LinearLayout panel;
    private final List<ToggleEntry> toggleEntries = new ArrayList<>();

    private boolean available;
    private int toggleMask;

    TrainerOverlay(Activity activity, ViewGroup parent, Listener listener, Runnable restoreGameFocus) {
        this.activity = activity;
        this.parent = parent;
        this.listener = listener;
        this.restoreGameFocus = restoreGameFocus;
        this.touchSlop = ViewConfiguration.get(activity).getScaledTouchSlop();
    }

    boolean isPanelOpen() {
        return backdrop != null && backdrop.getVisibility() == View.VISIBLE;
    }

    void updateState(boolean isAvailable, int newToggleMask) {
        this.available = isAvailable;
        this.toggleMask = newToggleMask;

        if (!isAvailable) {
            closePanel();
            if (fab != null) {
                fab.setVisibility(View.GONE);
            }
            return;
        }

        ensureViews();
        fab.setVisibility(View.VISIBLE);
        if (!isPanelOpen()) {
            fab.bringToFront();
        }
        refreshToggleViews();
    }

    void openPanel() {
        if (!available) {
            return;
        }
        ensureViews();
        refreshToggleViews();
        backdrop.setVisibility(View.VISIBLE);
        backdrop.bringToFront();
    }

    void closePanel() {
        if (!isPanelOpen()) {
            return;
        }
        backdrop.setVisibility(View.GONE);
        if (fab != null && available) {
            fab.bringToFront();
        }
        restoreGameFocus.run();
    }

    private void ensureViews() {
        if (fab != null && backdrop != null) {
            return;
        }
        createFab();
        createPanel();
    }

    private void createFab() {
        fab = new TextView(activity);
        fab.setText(R.string.trainer_fab_label);
        fab.setTextColor(COLOR_GOLD);
        fab.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        fab.setTypeface(Typeface.DEFAULT_BOLD);
        fab.setGravity(Gravity.CENTER);
        fab.setPadding(dp(10), dp(6), dp(10), dp(6));
        fab.setBackground(makeRoundedBg(COLOR_BG_FAB, COLOR_GOLD, dp(1), dp(14)));
        fab.setVisibility(View.GONE);

        int marginLeft = dp(12) + getSafeInsetLeft();
        int marginTop = dp(52);
        RelativeLayout.LayoutParams lp = new RelativeLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT,
            ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.leftMargin = marginLeft;
        lp.topMargin = marginTop;
        parent.addView(fab, lp);

        fab.setOnTouchListener(new View.OnTouchListener() {
            private float downRawX;
            private float downRawY;
            private int startLeft;
            private int startTop;
            private boolean dragging;

            @Override
            public boolean onTouch(View v, MotionEvent event) {
                switch (event.getActionMasked()) {
                    case MotionEvent.ACTION_DOWN: {
                        ViewGroup.MarginLayoutParams mlp = (ViewGroup.MarginLayoutParams) v.getLayoutParams();
                        downRawX = event.getRawX();
                        downRawY = event.getRawY();
                        startLeft = mlp.leftMargin;
                        startTop = mlp.topMargin;
                        dragging = false;
                        return true;
                    }
                    case MotionEvent.ACTION_MOVE: {
                        float dx = event.getRawX() - downRawX;
                        float dy = event.getRawY() - downRawY;
                        if (!dragging && (Math.abs(dx) > touchSlop || Math.abs(dy) > touchSlop)) {
                            dragging = true;
                        }
                        if (dragging) {
                            ViewGroup.MarginLayoutParams mlp = (ViewGroup.MarginLayoutParams) v.getLayoutParams();
                            int maxLeft = Math.max(0, parent.getWidth() - v.getWidth() - dp(4));
                            int maxTop = Math.max(0, parent.getHeight() - v.getHeight() - dp(4));
                            mlp.leftMargin = clamp((int) (startLeft + dx), dp(4), maxLeft);
                            mlp.topMargin = clamp((int) (startTop + dy), dp(4), maxTop);
                            v.setLayoutParams(mlp);
                        }
                        return true;
                    }
                    case MotionEvent.ACTION_UP: {
                        if (!dragging) {
                            if (isPanelOpen()) {
                                closePanel();
                            } else {
                                openPanel();
                            }
                        }
                        return true;
                    }
                    case MotionEvent.ACTION_CANCEL:
                        dragging = false;
                        return true;
                    default:
                        return false;
                }
            }
        });
    }

    private void createPanel() {
        backdrop = new FrameLayout(activity);
        backdrop.setBackgroundColor(COLOR_BG_BACKDROP);
        backdrop.setClickable(true);
        backdrop.setFocusable(true);
        backdrop.setVisibility(View.GONE);
        backdrop.setOnClickListener(v -> closePanel());

        panel = new LinearLayout(activity);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setBackground(makeRoundedBg(COLOR_BG_PANEL, COLOR_GOLD, dp(2), dp(10)));
        panel.setPadding(dp(12), dp(10), dp(12), dp(12));
        panel.setClickable(true); // prevent backdrop click from closing when tapping inside card

        // Header row
        LinearLayout header = new LinearLayout(activity);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout.LayoutParams titleLp = new LinearLayout.LayoutParams(
            0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        TextView title = new TextView(activity);
        title.setText(R.string.trainer_title);
        title.setTextColor(COLOR_GOLD);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        header.addView(title, titleLp);

        TextView closeBtn = new TextView(activity);
        closeBtn.setText("X");
        closeBtn.setTextColor(COLOR_TEXT_MAIN);
        closeBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        closeBtn.setTypeface(Typeface.DEFAULT_BOLD);
        closeBtn.setGravity(Gravity.CENTER);
        closeBtn.setPadding(dp(10), dp(4), dp(10), dp(4));
        closeBtn.setBackground(makeRoundedBg(COLOR_BTN_NORMAL, COLOR_BTN_STROKE, dp(1), dp(6)));
        closeBtn.setOnClickListener(v -> closePanel());
        header.addView(closeBtn, new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        panel.addView(header);

        // Scrollable content area
        ScrollView scroll = new ScrollView(activity);
        scroll.setVerticalScrollBarEnabled(true);
        LinearLayout content = new LinearLayout(activity);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setPadding(0, dp(6), 0, 0);

        // Section 1: Resource & Build
        addSectionHeader(content, R.string.trainer_sec_resource);
        addButtonRow(content,
            makeActionBtn(R.string.trainer_cash_50k, CHEAT_ADD_CASH_50K, false),
            makeActionBtn(R.string.trainer_cash_10k, CHEAT_ADD_CASH, false));
        addButtonRow(content,
            makeToggleBtn(R.string.trainer_instant_build, CHEAT_TOGGLE_INSTANT_BUILD, MASK_INSTANT_BUILD),
            makeToggleBtn(R.string.trainer_free_build, CHEAT_TOGGLE_FREE_BUILD, MASK_FREE_BUILD));
        addButtonRow(content,
            makeToggleBtn(R.string.trainer_ignore_prereqs, CHEAT_TOGGLE_IGNORE_PREREQS, MASK_IGNORE_PREREQS),
            makeToggleBtn(R.string.trainer_unlimited_power, CHEAT_TOGGLE_UNLIMITED_POWER, MASK_UNLIMITED_POWER));

        // Section 2: Combat & Unit
        addSectionHeader(content, R.string.trainer_sec_combat);
        addButtonRow(content,
            makeToggleBtn(R.string.trainer_god_mode, CHEAT_TOGGLE_GOD_MODE, MASK_GOD_MODE),
            makeActionBtn(R.string.trainer_heal_all, CHEAT_HEAL_ALL_UNITS, false));
        addButtonRow(content,
            makeActionBtn(R.string.trainer_max_veterancy, CHEAT_MAX_VETERANCY_SELECTED, false),
            makeActionBtn(R.string.trainer_kill_selected, CHEAT_KILL_SELECTED, true));

        // Section 3: General & Superweapon
        addSectionHeader(content, R.string.trainer_sec_general);
        addButtonRow(content,
            makeToggleBtn(R.string.trainer_no_cooldown, CHEAT_TOGGLE_NO_COOLDOWN, MASK_NO_COOLDOWN),
            makeActionBtn(R.string.trainer_unlock_sciences, CHEAT_UNLOCK_ALL_SCIENCES, false));
        addButtonRow(content,
            makeActionBtn(R.string.trainer_gen_pts_5, CHEAT_ADD_GENERAL_POINTS_5, false),
            makeActionBtn(R.string.trainer_gen_pt_1, CHEAT_ADD_GENERAL_POINT, false));

        // Section 4: Map & Match
        addSectionHeader(content, R.string.trainer_sec_map);
        addButtonRow(content,
            makeActionBtn(R.string.trainer_reveal_map, CHEAT_REVEAL_MAP, false),
            makeActionBtn(R.string.trainer_kill_enemies, CHEAT_KILL_ALL_ENEMIES, true));

        scroll.addView(content, new ViewGroup.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        panel.addView(scroll, new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        int panelWidth = Math.min(dp(360), Math.max(dp(260),
            (int) (activity.getResources().getDisplayMetrics().widthPixels * 0.78f)));
        FrameLayout.LayoutParams panelLp = new FrameLayout.LayoutParams(
            panelWidth, ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.CENTER);
        panelLp.topMargin = dp(12);
        panelLp.bottomMargin = dp(12);
        backdrop.addView(panel, panelLp);

        parent.addView(backdrop, new RelativeLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
    }

    private void addSectionHeader(LinearLayout container, int titleRes) {
        TextView tv = new TextView(activity);
        tv.setText(titleRes);
        tv.setTextColor(COLOR_TEXT_SECTION);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        tv.setTypeface(Typeface.DEFAULT_BOLD);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(8);
        lp.bottomMargin = dp(4);
        container.addView(tv, lp);
    }

    private void addButtonRow(LinearLayout container, TextView left, TextView right) {
        LinearLayout row = new LinearLayout(activity);
        row.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams leftLp = new LinearLayout.LayoutParams(
            0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        leftLp.rightMargin = dp(4);
        row.addView(left, leftLp);

        LinearLayout.LayoutParams rightLp = new LinearLayout.LayoutParams(
            0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        rightLp.leftMargin = dp(4);
        row.addView(right, rightLp);

        LinearLayout.LayoutParams rowLp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        rowLp.bottomMargin = dp(6);
        container.addView(row, rowLp);
    }

    private TextView makeBaseButton(int labelRes) {
        TextView btn = new TextView(activity);
        btn.setText(labelRes);
        btn.setTextColor(COLOR_TEXT_MAIN);
        btn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        btn.setTypeface(Typeface.DEFAULT_BOLD);
        btn.setGravity(Gravity.CENTER);
        btn.setMinHeight(dp(34));
        btn.setPadding(dp(8), dp(6), dp(8), dp(6));
        btn.setSingleLine(true);
        btn.setEllipsize(android.text.TextUtils.TruncateAt.END);
        return btn;
    }

    private TextView makeActionBtn(int labelRes, final int cheatId, final boolean danger) {
        final TextView btn = makeBaseButton(labelRes);
        final int bgColor = danger ? COLOR_BTN_DANGER : COLOR_BTN_NORMAL;
        final int strokeColor = danger ? COLOR_DANGER_EDGE : COLOR_BTN_STROKE;
        btn.setBackground(makeRoundedBg(bgColor, strokeColor, dp(1), dp(6)));
        btn.setOnClickListener(v -> {
            listener.onCheatTriggered(cheatId);
            btn.setBackground(makeRoundedBg(COLOR_GOLD, COLOR_GOLD, dp(1), dp(6)));
            btn.setTextColor(Color.BLACK);
            btn.postDelayed(() -> {
                btn.setBackground(makeRoundedBg(bgColor, strokeColor, dp(1), dp(6)));
                btn.setTextColor(COLOR_TEXT_MAIN);
            }, 140);
        });
        return btn;
    }

    private TextView makeToggleBtn(int labelRes, final int cheatId, final int maskBit) {
        TextView btn = makeBaseButton(labelRes);
        ToggleEntry entry = new ToggleEntry(btn, maskBit, labelRes);
        toggleEntries.add(entry);
        applyToggleStyle(entry);
        btn.setOnClickListener(v -> {
            toggleMask ^= maskBit; // optimistic immediate feedback until native pushes next frame state
            applyToggleStyle(entry);
            listener.onCheatTriggered(cheatId);
        });
        return btn;
    }

    private void refreshToggleViews() {
        for (ToggleEntry entry : toggleEntries) {
            applyToggleStyle(entry);
        }
    }

    private void applyToggleStyle(ToggleEntry entry) {
        boolean active = (toggleMask & entry.maskBit) != 0;
        String base = activity.getString(entry.labelRes);
        String state = activity.getString(active ? R.string.trainer_state_on : R.string.trainer_state_off);
        entry.view.setText(base + ": " + state);
        if (active) {
            entry.view.setBackground(makeRoundedBg(COLOR_BTN_ACTIVE, COLOR_ACTIVE_EDGE, dp(1), dp(6)));
            entry.view.setTextColor(COLOR_TEXT_ACTIVE);
        } else {
            entry.view.setBackground(makeRoundedBg(COLOR_BTN_NORMAL, COLOR_BTN_STROKE, dp(1), dp(6)));
            entry.view.setTextColor(COLOR_TEXT_MAIN);
        }
    }

    private GradientDrawable makeRoundedBg(int fillColor, int strokeColor, int strokePx, int radiusPx) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(fillColor);
        d.setStroke(strokePx, strokeColor);
        d.setCornerRadius(radiusPx);
        return d;
    }

    private int getSafeInsetLeft() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            WindowInsets insets = parent.getRootWindowInsets();
            if (insets != null) {
                DisplayCutout cutout = insets.getDisplayCutout();
                if (cutout != null) {
                    return cutout.getSafeInsetLeft();
                }
            }
        }
        return 0;
    }

    private int clamp(int val, int min, int max) {
        return Math.max(min, Math.min(max, val));
    }

    private int dp(int value) {
        return Math.round(TypedValue.applyDimension(
            TypedValue.COMPLEX_UNIT_DIP, value, activity.getResources().getDisplayMetrics()));
    }
}
