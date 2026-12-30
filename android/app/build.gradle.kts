plugins {
    id("com.android.application")
}

android {
    namespace = "com.demonstar.port"
    compileSdk = 34

    defaultConfig {
        applicationId = "com.demonstar.port"
        minSdk = 26
        targetSdk = 34
        versionCode = 1
        versionName = "0.1-debug"
        ndk {
            abiFilters += listOf("arm64-v8a")
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
        }
    }

    // games/<id>/... becomes assets/<id>/... so the host can unpack it at first run
    sourceSets.getByName("main").assets.srcDirs("src/main/assets", "../../games")

    buildTypes {
        getByName("debug") {
            isMinifyEnabled = false
            isJniDebuggable = true
        }
    }

    packaging {
        jniLibs {
            useLegacyPackaging = true
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
