plugins {
    id("com.android.application")
}

// The native side is the unified CMake project: src/main/cpp/CMakeLists.txt only
// forwards to ../../../../../../.. so Gradle and the desktop builds share one tree.
android {
    namespace = "com.demonstar.port"
    compileSdk = 34
    // Null-safe: Kotlin DSL throws "getenv(...) must not be null" when the
    // platform-typed result is assigned to a non-null property.
    System.getenv("DS_BUILD_TOOLS_VERSION")?.takeIf { it.isNotBlank() }?.let { buildToolsVersion = it }

    defaultConfig {
        applicationId = "com.demonstar.port"
        minSdk = 26
        targetSdk = 34
        versionCode = (System.getenv("DS_VERSION_CODE") ?: "1").toInt()
        versionName = System.getenv("DS_VERSION_NAME") ?: "2.0.0-debug"
        ndk {
            abiFilters += listOf("arm64-v8a")
        }
    }

    // Game data (games/ds1, games/sm1) is packaged from the repository root so the
    // runtime finds assets/ds1/ds.exe and assets/sm1/ds.exe after unpacking.
    sourceSets.getByName("main").assets.srcDirs("src/main/assets", "../../../../games")

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = System.getenv("DS_CMAKE_VERSION") ?: "3.22.1"
        }
    }

    buildTypes {
        getByName("debug") {
            isMinifyEnabled = false
            isJniDebuggable = true
            isDebuggable = true
        }
        getByName("release") {
            isMinifyEnabled = false
        }
    }

    packaging {
        jniLibs.useLegacyPackaging = true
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
