package com.OGR.ds_alpha_ads;

import android.annotation.SuppressLint;
import android.app.Activity;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.webkit.ConsoleMessage;
import android.webkit.JsPromptResult;
import android.webkit.PermissionRequest;
import android.webkit.WebChromeClient;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;

/**
 * Host activity of the reconstructed Cordova 9 shell.
 *
 * The APK that this project was recovered from is a pure WebView container:
 * there is no native game library, the whole game lives in
 * assets/www (Construct 2 export: c2runtime.js + data.js + media/).
 */
public class MainActivity extends Activity {

    private static final String TAG = "Oldroid";
    private static final String START_URL = "file:///android_asset/www/index.html";

    private WebView webView;
    private CordovaBridge bridge;

    /**
     * The bundled cordova.js boots with the EVAL_BRIDGE transport. The
     * reconstructed host implements the polling transport, so right after the
     * page is loaded the JS side is switched over to polling. Retries are
     * needed because cordova/init runs on DOMContentLoaded.
     */
    private static final String ENABLE_POLLING_JS =
            "(function(){"
            + "var n=0;"
            + "var t=setInterval(function(){"
            + "  n++;"
            + "  try{"
            + "    if(window.cordova&&cordova.require){"
            + "      var e=cordova.require('cordova/exec');"
            + "      if(e&&e.setNativeToJsBridgeMode){"
            + "        e.setNativeToJsBridgeMode(0);"
            + "        clearInterval(t);"
            + "      }"
            + "    }"
            + "  }catch(err){}"
            + "  if(n>200){clearInterval(t);}"
            + "},50);"
            + "})();";

    @SuppressLint({"SetJavaScriptEnabled", "AddJavascriptInterface"})
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        Window window = getWindow();
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        window.setFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN,
                WindowManager.LayoutParams.FLAG_FULLSCREEN);
        window.setBackgroundDrawableResource(android.R.color.black);

        bridge = new CordovaBridge(this);

        webView = new WebView(this);
        webView.setBackgroundColor(0xFF000000);

        WebSettings s = webView.getSettings();
        s.setJavaScriptEnabled(true);
        s.setDomStorageEnabled(true);
        s.setDatabaseEnabled(true);
        s.setAllowFileAccess(true);
        s.setAllowContentAccess(true);
        // file:// pages must be allowed to load their own media through XHR.
        s.setAllowFileAccessFromFileURLs(true);
        s.setAllowUniversalAccessFromFileURLs(true);
        s.setMediaPlaybackRequiresUserGesture(false);
        s.setLoadWithOverviewMode(true);
        s.setUseWideViewPort(true);
        s.setSupportZoom(false);
        s.setBuiltInZoomControls(false);
        s.setCacheMode(WebSettings.LOAD_DEFAULT);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.LOLLIPOP) {
            s.setMixedContentMode(WebSettings.MIXED_CONTENT_ALWAYS_ALLOW);
        }

        webView.setWebViewClient(new WebViewClient() {
            @Override
            public void onPageFinished(WebView view, String url) {
                super.onPageFinished(view, url);
                Log.i(TAG, "page finished: " + url);
                view.evaluateJavascript(ENABLE_POLLING_JS, null);
            }
        });

        webView.setWebChromeClient(new WebChromeClient() {
            @Override
            public boolean onJsPrompt(WebView view, String url, String message,
                                      String defaultValue, JsPromptResult result) {
                if (bridge.onJsPrompt(message, defaultValue, result)) {
                    return true;
                }
                return super.onJsPrompt(view, url, message, defaultValue, result);
            }

            @Override
            public boolean onConsoleMessage(ConsoleMessage cm) {
                Log.i(TAG, "[js] " + cm.message() + " @" + cm.lineNumber());
                return true;
            }

            @Override
            public void onPermissionRequest(final PermissionRequest request) {
                runOnUiThread(new Runnable() {
                    @Override
                    public void run() {
                        request.grant(request.getResources());
                    }
                });
            }
        });

        setContentView(webView);
        webView.loadUrl(START_URL);
    }

    @Override
    protected void onPause() {
        super.onPause();
        if (webView != null) {
            webView.onPause();
            webView.pauseTimers();
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (webView != null) {
            webView.resumeTimers();
            webView.onResume();
            webView.bringToFront();
        }
    }

    @Override
    public void onBackPressed() {
        // The game has no in-app navigation: leave the app.
        finish();
    }

    @Override
    protected void onDestroy() {
        if (webView != null) {
            webView.loadUrl("about:blank");
            webView.destroy();
            webView = null;
        }
        super.onDestroy();
    }
}
