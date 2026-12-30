plugins {
    id("com.android.application")
}

// Recovered Cordova 9 / Construct 2 shell: there is no native code, the game is
// entirely assets/www (c2runtime.js + data.js + media). Sources live one level up
// so the tree stays identical to the upstream oldroid branch layout.
android {
    namespace = "com.OGR.ds_alpha_ads"
    compileSdk = 34

    defaultConfig {
        applicationId = "com.OGR.ds_alpha_ads"
        minSdk = 23
        targetSdk = 34
        versionCode = 10315
        versionName = "0.1.0 Beta Build 3"
    }

    sourceSets.getByName("main") {
        manifest.srcFile("../../AndroidManifest.xml")
        java.srcDirs("../../java")
        assets.srcDirs("../../assets")
        res.srcDirs("../../res")
    }

    buildTypes {
        getByName("debug") {
            isMinifyEnabled = false
            isDebuggable = true
        }
        getByName("release") {
            isMinifyEnabled = false
        }
    }

    // assets/www is ~60 MB of png/ogg; keep them uncompressed so the WebView can
    // stream them straight out of the APK.
    androidResources {
        noCompress += listOf("ogg", "png", "js", "json")
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    lint {
        abortOnError = false
        checkReleaseBuilds = false
    }
}
