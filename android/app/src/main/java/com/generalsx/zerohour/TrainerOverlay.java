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

// GeneralsX @feature trainer Floating Control Dock + Single-Player Trainer overlay.
// Dock provides: Eye (hide/show all other floating buttons, draggable), Unselect (1-tap deselect),
// Pan Lock (1-finger camera pan only without moving units/rally points), and Cheats (single-player).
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
    private static final int COLOR_BG_DOCK      = 0xCC101418;
    private static final int COLOR_BG_PANEL     = 0xF0141920;
    private static final int COLOR_BG_BACKDROP  = 0x80000000;
    private static final int COLOR_BTN_NORMAL   = 0xFF232A34;
    private static final int COLOR_BTN_STROKE   = 0xFF4C5664;
    private static final int COLOR_BTN_ACTIVE   = 0xFF1F4E2E;
    private static final int COLOR_BTN_DANGER   = 0xFF4A2024;
    private static final int COLOR_DANGER_EDGE  = 0xFFD9534F;
    private static final int COLOR_ACTIVE_EDGE  = 0xFF4CD964;
    private static final int COLOR_MUTED_EDGE   = 0xFF6B7280;
    private static final int COLOR_TEXT_MAIN    = 0xFFF2F4F7;
    private static final int COLOR_TEXT_SECTION = 0xFFFFC93C;
    private static final int COLOR_TEXT_ACTIVE  = 0xFF9BFFAE;

    private static final long IDLE_FADE_DELAY_MS = 3500L;
    private static final float IDLE_ALPHA = 0.45f;
    private static final float IDLE_ALPHA_PAN_ACTIVE = 0.65f;

    interface Listener {
        void onCheatTriggered(int cheatId);
        void onDeselect();
        void onPanLockChanged(boolean locked);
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

    private LinearLayout dock;
    private TextView eyeBtn;
    private TextView unselectBtn;
    private TextView panBtn;
    private TextView cheatBtn;

    private FrameLayout backdrop;
    private LinearLayout panel;
    private final List<ToggleEntry> toggleEntries = new ArrayList<>();

    private boolean inMatch;
    private boolean cheatsAvailable;
    private boolean panLock;
    private boolean dockExpanded = true;
    private int toggleMask;

    private final Runnable fadeDockTask = () -> {
        if (dock != null && inMatch && !isPanelOpen()) {
            float target = panLock ? IDLE_ALPHA_PAN_ACTIVE : IDLE_ALPHA;
            dock.animate().alpha(target).setDuration(250).start();
        }
    };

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

    void updateState(boolean isInMatch, boolean isCheatsAvailable, int newToggleMask, boolean newPanLock) {
        this.inMatch = isInMatch;
        this.cheatsAvailable = isCheatsAvailable;
        this.toggleMask = newToggleMask;
        this.panLock = newPanLock;

        if (!isInMatch) {
            closePanel();
            if (dock != null) {
                dock.removeCallbacks(fadeDockTask);
                dock.setVisibility(View.GONE);
            }
            return;
        }

        ensureViews();
        dock.setVisibility(View.VISIBLE);
        refreshDockControls();
        refreshToggleViews();
        if (!isPanelOpen()) {
            dock.bringToFront();
        }
        bumpDockOpacity();
    }

    void openPanel() {
        if (!cheatsAvailable) {
            return;
        }
        ensureViews();
        refreshToggleViews();
        backdrop.setVisibility(View.VISIBLE);
        backdrop.bringToFront();
        if (dock != null) {
            dock.removeCallbacks(fadeDockTask);
            dock.setAlpha(1.0f);
        }
    }

    void closePanel() {
        if (!isPanelOpen()) {
            return;
        }
        backdrop.setVisibility(View.GONE);
        if (dock != null && inMatch) {
            dock.bringToFront();
            bumpDockOpacity();
        }
        restoreGameFocus.run();
    }

    private void bumpDockOpacity() {
        if (dock == null) {
            return;
        }
        dock.animate().cancel();
        dock.setAlpha(1.0f);
        dock.removeCallbacks(fadeDockTask);
        if (!isPanelOpen()) {
            dock.postDelayed(fadeDockTask, IDLE_FADE_DELAY_MS);
        }
    }

    private void ensureViews() {
        if (dock != null && backdrop != null) {
            return;
        }
        createDock();
        createPanel();
    }

    private void createDock() {
        dock = new LinearLayout(activity);
        dock.setOrientation(LinearLayout.HORIZONTAL);
        dock.setGravity(Gravity.CENTER_VERTICAL);
        dock.setBackground(makeRoundedBg(COLOR_BG_DOCK, COLOR_BTN_STROKE, dp(1), dp(16)));
        dock.setPadding(dp(4), dp(4), dp(4), dp(4));
        dock.setVisibility(View.GONE);
        dock.setClickable(true);

        // Eye toggle button (also acts as drag handle for the entire dock)
        eyeBtn = makeDockButton("\uD83D\uDC41", COLOR_BG_DOCK, COLOR_GOLD, COLOR_GOLD);
        LinearLayout.LayoutParams eyeLp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        dock.addView(eyeBtn, eyeLp);

        // Unselect / Cancel button
        unselectBtn = makeDockButton(
            "\u2715 " + activity.getString(R.string.trainer_btn_deselect),
            COLOR_BTN_NORMAL, COLOR_BTN_STROKE, COLOR_TEXT_MAIN);
        LinearLayout.LayoutParams unselLp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        unselLp.leftMargin = dp(4);
        unselectBtn.setOnClickListener(v -> {
            bumpDockOpacity();
            listener.onDeselect();
            flashButton(unselectBtn, COLOR_BTN_NORMAL, COLOR_BTN_STROKE, COLOR_TEXT_MAIN);
        });
        dock.addView(unselectBtn, unselLp);

        // Pan Lock toggle button (1-finger camera scroll only)
        panBtn = makeDockButton(
            "\u270B " + activity.getString(R.string.trainer_btn_pan),
            COLOR_BTN_NORMAL, COLOR_BTN_STROKE, COLOR_TEXT_MAIN);
        LinearLayout.LayoutParams panLp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        panLp.leftMargin = dp(4);
        panBtn.setOnClickListener(v -> {
            panLock = !panLock;
            refreshDockControls();
            bumpDockOpacity();
            listener.onPanLockChanged(panLock);
        });
        dock.addView(panBtn, panLp);

        // Cheats button (only visible in single-player / skirmish / challenge)
        cheatBtn = makeDockButton(
            activity.getString(R.string.trainer_fab_label),
            COLOR_BTN_NORMAL, COLOR_GOLD, COLOR_GOLD);
        LinearLayout.LayoutParams cheatLp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        cheatLp.leftMargin = dp(4);
        cheatBtn.setOnClickListener(v -> {
            bumpDockOpacity();
            if (isPanelOpen()) {
                closePanel();
            } else {
                openPanel();
            }
        });
        dock.addView(cheatBtn, cheatLp);

        RelativeLayout.LayoutParams lp = new RelativeLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT,
            ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.leftMargin = dp(12) + getSafeInsetLeft();
        lp.topMargin = dp(52);
        parent.addView(dock, lp);

        // Dragging or tapping the Eye button moves the whole dock or toggles visibility of other buttons.
        eyeBtn.setOnTouchListener(new View.OnTouchListener() {
            private float downRawX;
            private float downRawY;
            private int startLeft;
            private int startTop;
            private boolean dragging;

            @Override
            public boolean onTouch(View v, MotionEvent event) {
                switch (event.getActionMasked()) {
                    case MotionEvent.ACTION_DOWN: {
                        ViewGroup.MarginLayoutParams mlp = (ViewGroup.MarginLayoutParams) dock.getLayoutParams();
                        downRawX = event.getRawX();
                        downRawY = event.getRawY();
                        startLeft = mlp.leftMargin;
                        startTop = mlp.topMargin;
                        dragging = false;
                        bumpDockOpacity();
                        return true;
                    }
                    case MotionEvent.ACTION_MOVE: {
                        float dx = event.getRawX() - downRawX;
                        float dy = event.getRawY() - downRawY;
                        if (!dragging && (Math.abs(dx) > touchSlop || Math.abs(dy) > touchSlop)) {
                            dragging = true;
                        }
                        if (dragging) {
                            ViewGroup.MarginLayoutParams mlp = (ViewGroup.MarginLayoutParams) dock.getLayoutParams();
                            int maxLeft = Math.max(0, parent.getWidth() - dock.getWidth() - dp(4));
                            int maxTop = Math.max(0, parent.getHeight() - dock.getHeight() - dp(4));
                            mlp.leftMargin = clamp((int) (startLeft + dx), dp(4), maxLeft);
                            mlp.topMargin = clamp((int) (startTop + dy), dp(4), maxTop);
                            dock.setLayoutParams(mlp);
                        }
                        return true;
                    }
                    case MotionEvent.ACTION_UP: {
                        if (!dragging) {
                            dockExpanded = !dockExpanded;
                            refreshDockControls();
                            clampDockInsideParent();
                        }
                        bumpDockOpacity();
                        return true;
                    }
                    case MotionEvent.ACTION_CANCEL:
                        dragging = false;
                        bumpDockOpacity();
                        return true;
                    default:
                        return false;
                }
            }
        });
    }

    private void clampDockInsideParent() {
        if (dock == null) {
            return;
        }
        dock.post(() -> {
            if (dock == null || parent.getWidth() <= 0 || parent.getHeight() <= 0) {
                return;
            }
            ViewGroup.MarginLayoutParams mlp = (ViewGroup.MarginLayoutParams) dock.getLayoutParams();
            int maxLeft = Math.max(0, parent.getWidth() - dock.getWidth() - dp(4));
            int maxTop = Math.max(0, parent.getHeight() - dock.getHeight() - dp(4));
            int clampedLeft = clamp(mlp.leftMargin, dp(4), maxLeft);
            int clampedTop = clamp(mlp.topMargin, dp(4), maxTop);
            if (clampedLeft != mlp.leftMargin || clampedTop != mlp.topMargin) {
                mlp.leftMargin = clampedLeft;
                mlp.topMargin = clampedTop;
                dock.setLayoutParams(mlp);
            }
        });
    }

    private void refreshDockControls() {
        if (dock == null) {
            return;
        }
        if (eyeBtn != null) {
            int eyeStroke = dockExpanded ? COLOR_GOLD : COLOR_MUTED_EDGE;
            int eyeText = dockExpanded ? COLOR_GOLD : 0xFFB0B7C3;
            eyeBtn.setBackground(makeRoundedBg(COLOR_BTN_NORMAL, eyeStroke, dp(1), dp(12)));
            eyeBtn.setTextColor(eyeText);
        }
        int vis = dockExpanded ? View.VISIBLE : View.GONE;
        if (unselectBtn != null) {
            unselectBtn.setVisibility(vis);
        }
        if (panBtn != null) {
            panBtn.setVisibility(vis);
            if (panLock) {
                panBtn.setBackground(makeRoundedBg(COLOR_BTN_ACTIVE, COLOR_ACTIVE_EDGE, dp(1), dp(12)));
                panBtn.setTextColor(COLOR_TEXT_ACTIVE);
            } else {
                panBtn.setBackground(makeRoundedBg(COLOR_BTN_NORMAL, COLOR_BTN_STROKE, dp(1), dp(12)));
                panBtn.setTextColor(COLOR_TEXT_MAIN);
            }
        }
        if (cheatBtn != null) {
            cheatBtn.setVisibility((dockExpanded && cheatsAvailable) ? View.VISIBLE : View.GONE);
        }
    }

    private TextView makeDockButton(String label, int bgColor, int strokeColor, int textColor) {
        TextView tv = new TextView(activity);
        tv.setText(label);
        tv.setTextColor(textColor);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        tv.setTypeface(Typeface.DEFAULT_BOLD);
        tv.setGravity(Gravity.CENTER);
        tv.setPadding(dp(9), dp(5), dp(9), dp(5));
        tv.setSingleLine(true);
        tv.setBackground(makeRoundedBg(bgColor, strokeColor, dp(1), dp(12)));
        return tv;
    }

    private void flashButton(TextView btn, int baseBg, int baseStroke, int baseText) {
        btn.setBackground(makeRoundedBg(COLOR_GOLD, COLOR_GOLD, dp(1), dp(12)));
        btn.setTextColor(Color.BLACK);
        btn.postDelayed(() -> {
            btn.setBackground(makeRoundedBg(baseBg, baseStroke, dp(1), dp(12)));
            btn.setTextColor(baseText);
        }, 140);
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
        panel.setClickable(true);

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
            toggleMask ^= maskBit;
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
