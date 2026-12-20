plugins {
    id("com.android.application") version "9.1.0"
}

android {
    namespace = "org.noxmac.android"
    compileSdk {
        version = release(36) { minorApiLevel = 1 }
    }

    defaultConfig {
        applicationId = "org.noxmac.android"
        minSdk = 30
        targetSdk = 36
        versionCode = 10
        versionName = "0.1.9"
        ndk { abiFilters += "arm64-v8a" }
    }

    sourceSets.named("main") {
        java.srcDir(rootProject.file("../vendor/sdl/android-project/app/src/main/java"))
        assets.srcDir(rootProject.file(".work/package/assets"))
        jniLibs.srcDir(rootProject.file(".work/package/jniLibs"))
    }
}

tasks.named("preBuild") {
    doFirst {
        check(rootProject.file(".work/package/jniLibs/arm64-v8a/libnoxcore.so").isFile) {
            "Build the native engine with ./build.sh first."
        }
    }
}
