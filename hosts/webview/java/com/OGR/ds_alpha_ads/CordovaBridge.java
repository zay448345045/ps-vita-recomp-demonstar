package com.OGR.ds_alpha_ads;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.graphics.Color;
import android.net.Uri;
import android.os.Build;
import android.util.Log;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.webkit.JsPromptResult;

import org.json.JSONArray;

import java.util.LinkedList;

/**
 * Minimal re-implementation of the native half of the Cordova 9 Android bridge.
 *
 * The original APK shipped cordova.js with the prompt based transport
 * (assets/www/cordova-js-src/android/promptbasednativeapi.js), so the WebView
 * host only has to answer three prompt "modes":
 *
 *   gap_init:<mode>        -> returns the bridge secret
 *   gap_bridge_mode:<sec>  -> switch of native -> JS transport, acknowledge
 *   gap_poll:<sec>         -> returns queued native -> JS messages
 *   gap:<json>             -> executes a JS -> native call, may return messages
 *
 * Only the two plugins declared in assets/www/cordova_plugins.js
 * (cordova-plugin-statusbar, cordova-plugin-inappbrowser) plus the internal
 * CoreAndroid service are implemented; every other service is acknowledged so
 * that cordova fires "deviceready" and the Construct 2 runtime starts.
 */
public class CordovaBridge {

    private static final String TAG = "OldroidBridge";
    private static final int BRIDGE_SECRET = 1;

    private final Activity activity;
    private final LinkedList<String> nativeToJsQueue = new LinkedList<String>();

    public CordovaBridge(Activity activity) {
        this.activity = activity;
    }

    /* ------------------------------------------------------------------ */
    /* Prompt entry point                                                  */
    /* ------------------------------------------------------------------ */

    public boolean onJsPrompt(String message, String defaultValue, JsPromptResult result) {
        if (defaultValue == null) {
            return false;
        }
        try {
            if (defaultValue.startsWith("gap_init:")) {
                result.confirm(String.valueOf(BRIDGE_SECRET));
                return true;
            }
            if (defaultValue.startsWith("gap_bridge_mode:")) {
                result.confirm("");
                return true;
            }
            if (defaultValue.startsWith("gap_poll:")) {
                result.confirm(drainQueue());
                return true;
            }
            if (defaultValue.startsWith("gap:")) {
                JSONArray args = new JSONArray(defaultValue.substring(4));
                int secret = args.getInt(0);
                String service = args.getString(1);
                String action = args.getString(2);
                String callbackId = args.getString(3);
                if (secret != BRIDGE_SECRET) {
                    result.confirm("");
                    return true;
                }
                String ret = exec(service, action, callbackId, message);
                if (ret != null && ret.length() > 0) {
                    result.confirm(ret);
                } else {
                    result.confirm(drainQueue());
                }
                return true;
            }
        } catch (Exception e) {
            Log.w(TAG, "bridge prompt failed: " + e);
            result.confirm("");
            return true;
        }
        return false;
    }

    /* ------------------------------------------------------------------ */
    /* JS -> native dispatch                                               */
    /* ------------------------------------------------------------------ */

    private String exec(String service, String action, String callbackId, String argsJson) {
        Log.d(TAG, "exec " + service + "." + action + " (" + callbackId + ")");
        try {
            if ("StatusBar".equals(service)) {
                return execStatusBar(action, callbackId, argsJson);
            }
            if ("InAppBrowser".equals(service)) {
                return execInAppBrowser(action, callbackId, argsJson);
            }
            if ("CoreAndroid".equals(service)) {
                if ("messageChannel".equals(action)) {
                    return callback(true, false, 0, callbackId, "s'messageChannel'");
                }
                return callback(true, false, 0, callbackId, "");
            }
            // Unknown service: acknowledge so cordova keeps going.
            return callback(true, false, 0, callbackId, "");
        } catch (Exception e) {
            return callback(false, false, 0, callbackId,
                    "s" + quote("bridge failure: " + e.getMessage()));
        }
    }

    private String execStatusBar(String action, String callbackId, String argsJson) {
        if ("show".equals(action)) {
            setStatusBarVisible(true);
            return callback(true, false, 0, callbackId, "");
        }
        if ("hide".equals(action)) {
            setStatusBarVisible(false);
            return callback(true, false, 0, callbackId, "");
        }
        if ("isVisible".equals(action)) {
            return callback(true, false, 0, callbackId, "t");
        }
        if ("backgroundColorByHexString".equals(action)) {
            try {
                JSONArray args = new JSONArray(argsJson);
                int argb = 0xFF000000 | Color.parseColor(args.getString(0));
                activity.getWindow().setStatusBarColor(argb);
            } catch (Exception ignored) {
            }
            return callback(true, false, 0, callbackId, "");
        }
        // overlaysWebView / style* are accepted and ignored.
        return callback(true, false, 0, callbackId, "");
    }

    private String execInAppBrowser(String action, String callbackId, String argsJson) {
        if ("open".equals(action)) {
            String url = "";
            try {
                JSONArray args = new JSONArray(argsJson);
                url = args.getString(0);
            } catch (Exception ignored) {
            }
            if (url.length() > 0) {
                try {
                    Intent i = new Intent(Intent.ACTION_VIEW, Uri.parse(url));
                    i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                    activity.startActivity(i);
                } catch (ActivityNotFoundException e) {
                    Log.w(TAG, "no browser for " + url);
                }
            }
            return callback(true, false, 0, callbackId, "s" + quote("_system"));
        }
        return callback(true, false, 0, callbackId, "s" + quote("_system"));
    }

    private void setStatusBarVisible(boolean visible) {
        Window w = activity.getWindow();
        View decor = w.getDecorView();
        if (visible) {
            decor.setSystemUiVisibility(
                    decor.getSystemUiVisibility() & ~View.SYSTEM_UI_FLAG_FULLSCREEN);
        } else {
            decor.setSystemUiVisibility(
                    decor.getSystemUiVisibility() | View.SYSTEM_UI_FLAG_FULLSCREEN);
        }
    }

    /* ------------------------------------------------------------------ */
    /* native -> JS encoding (NativeToJsMessageQueue compatible)           */
    /* ------------------------------------------------------------------ */

    /** Encodes one callback message: {@code S<keep><status> <callbackId> <payload>}. */
    private String callback(boolean success, boolean keepCallback, int status,
                            String callbackId, String payload) {
        StringBuilder sb = new StringBuilder();
        sb.append(success ? 'S' : 'F');
        sb.append(keepCallback ? '1' : '0');
        sb.append(status);
        sb.append(' ');
        sb.append(callbackId);
        sb.append(' ');
        if (payload != null) {
            sb.append(payload);
        }
        String msg = sb.toString();
        // Synchronous transports (exec return value / gap_poll) consume the
        // message directly; the queue only carries messages produced outside a
        // bridge call.
        return msg;
    }

    /** JS side quotes payload strings with single quotes; escape accordingly. */
    private static String quote(String s) {
        if (s == null) {
            return "''";
        }
        return "'" + s.replace("\\", "\\\\").replace("'", "\\'") + "'";
    }

    private String drainQueue() {
        if (nativeToJsQueue.isEmpty()) {
            return "";
        }
        StringBuilder sb = new StringBuilder();
        while (!nativeToJsQueue.isEmpty()) {
            sb.append(nativeToJsQueue.removeFirst());
        }
        return sb.toString();
    }
}
