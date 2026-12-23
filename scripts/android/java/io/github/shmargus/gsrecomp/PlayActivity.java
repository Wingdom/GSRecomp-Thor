package io.github.shmargus.gsrecomp;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.ActivityOptions;
import android.content.ComponentName;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.util.Log;
import android.view.Display;

import java.io.File;
import java.io.FileInputStream;
import java.io.InputStream;
import java.util.Locale;

// GSRecomp-Thor: one game, started from a frontend (Cocoon, ES-DE,
// NeoStation) or adb, with no tap on the collection screen.
//
//   am start -n io.github.shmargus.gsrecomp/.PlayActivity --es game tbs
//   am start -n io.github.shmargus.gsrecomp/.PlayActivity --es rom /sdcard/ROMs/gba/Golden Sun.gba
//   am start -n io.github.shmargus.gsrecomp/.PlayActivity -a android.intent.action.VIEW -d <file or content URI>
//
// The dev app (build_apk.py without --release) answers under its own id,
// with the class named in full, as the Java package stays the same:
//   am start -n io.github.shmargus.gsrecomp.dev/io.github.shmargus.gsrecomp.PlayActivity --es game tbs
//
// "game" is tbs or tla (also 1/2, gs1/gs2, BrokenSeal/LostAge). A ROM, by
// path or URI, only says which game: the code in its header (AGS = The
// Broken Seal, AGF = The Lost Age), else its file name. The game plays the
// copy the collection keeps in GSRecomp/ROMs, as a tap on its cartridge would.
//
// A game already running comes back to the front instead. Otherwise the
// collection opens on the main screen (display 0; ThorPanel puts the panel
// on the other) and plays the game as soon as nothing else is on screen
// (collection_main.cpp, takePlayRequest); quitting that game closes the
// collection, back to the frontend. No intent filter: frontends name the
// activity, and the app stays out of every "Open with" list.
//
// Idea from GBA-DUO's and GBA-DS's frontend launch entries; no code taken.
public class PlayActivity extends Activity {
    private static final String TAG = "GSR_PLAY";
    static final int NONE = -1, BROKEN_SEAL = 0, LOST_AGE = 1;

    private static volatile int request = NONE;

    // The game asked for, once: LauncherActivity.takePlayRequest.
    static int take() {
        int asked = request;
        request = NONE;
        return asked;
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        StringBuilder how = new StringBuilder();
        int game = which(getIntent(), how);
        String name = game == BROKEN_SEAL ? "The Broken Seal" : game == LOST_AGE ? "The Lost Age" : "no game";
        if (bringBackRunningGame()) {
            Log.i(TAG, "play: " + name + " (" + how + "): a game is running; brought it back");
        } else {
            request = game;
            Log.i(TAG, "play: " + name + " (" + how + "): collection on display 0");
            Intent launcher = new Intent(this, LauncherActivity.class)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            try {
                startActivity(launcher, ActivityOptions.makeBasic()
                    .setLaunchDisplayId(Display.DEFAULT_DISPLAY).toBundle());
            } catch (RuntimeException refused) {
                startActivity(launcher);
            }
        }
        finish();
    }

    private boolean bringBackRunningGame() {
        ActivityManager manager = getSystemService(ActivityManager.class);
        if (manager == null) return false;
        for (ActivityManager.AppTask task : manager.getAppTasks()) {
            ComponentName top;
            try {
                top = task.getTaskInfo().topActivity;
            } catch (RuntimeException gone) {
                continue;
            }
            if (top == null) continue;
            String type = top.getClassName();
            if (type.endsWith(".GameActivity") || type.endsWith(".SessionActivity")) {
                task.moveToFront();
                return true;
            }
        }
        return false;
    }

    private int which(Intent intent, StringBuilder how) {
        String game = intent.getStringExtra("game");
        if (game != null) {
            how.append("game \"").append(game).append('"');
            return named(game);
        }
        String path = intent.getStringExtra("rom");
        Uri uri = intent.getData();
        if (path == null && uri != null && uri.getScheme() == null) path = uri.toString();
        if (path == null && uri != null && "file".equals(uri.getScheme())) path = uri.getPath();
        String code = null, file = null;
        if (path != null) {
            how.append("rom ").append(path);
            file = new File(path).getName();
            try (InputStream in = new FileInputStream(path)) {
                code = headerCode(in);
            } catch (Exception unreadable) {
                how.append(" (unreadable)");
            }
        } else if (uri != null) {
            how.append("uri ").append(uri);
            file = uri.getLastPathSegment();
            if (file != null) file = new File(file).getName();
            try (InputStream in = getContentResolver().openInputStream(uri)) {
                if (in != null) code = headerCode(in);
            } catch (Exception unreadable) {
                how.append(" (unreadable)");
            }
        } else {
            how.append("nothing named");
            return NONE;
        }
        if (code != null) {
            how.append(", header ").append(code);
            if (code.startsWith("AGS")) return BROKEN_SEAL;
            if (code.startsWith("AGF")) return LOST_AGE;
        }
        int byName = file == null ? NONE : fromName(file);
        if (byName != NONE) how.append(", file name");
        return byName;
    }

    // tbs / tla, 1 / 2, gs1 / gs2, BrokenSeal / LostAge, any case.
    static int named(String game) {
        String g = game.toLowerCase(Locale.ROOT).replaceAll("[^a-z0-9]", "");
        switch (g) {
            case "tbs": case "1": case "gs1": case "gs": case "brokenseal":
            case "thebrokenseal": case "goldensun": case "goldensunthebrokenseal":
                return BROKEN_SEAL;
            case "tla": case "2": case "gs2": case "lostage": case "thelostage":
            case "goldensun2": case "goldensunthelostage":
                return LOST_AGE;
            default:
                return NONE;
        }
    }

    // The four-letter game code at 0xAC of a GBA ROM.
    static String headerCode(InputStream in) throws java.io.IOException {
        byte[] head = new byte[0xB0];
        int have = 0;
        while (have < head.length) {
            int n = in.read(head, have, head.length - have);
            if (n < 0) return null;
            have += n;
        }
        for (int i = 0xAC; i < 0xB0; ++i)
            if (head[i] < 0x20 || head[i] > 0x7E) return null;
        return new String(head, 0xAC, 4, java.nio.charset.StandardCharsets.US_ASCII);
    }

    // A ROM's file name: The Lost Age first, since "Golden Sun" names both.
    static int fromName(String file) {
        String f = file.toLowerCase(Locale.ROOT).replaceAll("[^a-z0-9]", "");
        if (f.contains("lostage") || f.contains("goldensun2") || f.contains("goldensunii")
                || f.startsWith("tla") || f.startsWith("gs2"))
            return LOST_AGE;
        if (f.contains("brokenseal") || f.contains("goldensun") || f.startsWith("tbs")
                || f.startsWith("gs1"))
            return BROKEN_SEAL;
        return NONE;
    }
}
