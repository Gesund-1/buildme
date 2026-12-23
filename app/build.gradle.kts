plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
}
android {
    namespace = "com.finance.app"
    compileSdk = 35
    defaultConfig {
        applicationId = "com.finance.app"
        minSdk = 24
        targetSdk = 35
        versionCode = 3
        versionName = "2.0"
        ndk { abiFilters += listOf("armeabi-v7a", "arm64-v8a") }
    }
    // Kunci debug tetap, agar APK baru bisa menimpa yang lama tanpa hapus data
    signingConfigs.getByName("debug") {
        storeFile = rootProject.file("debug.p12")
        storeType = "pkcs12"
        storePassword = "android"
        keyAlias = "androiddebugkey"
        keyPassword = "android"
    }
    buildFeatures { compose = true }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions { jvmTarget = "17" }
}
dependencies {
    implementation(platform("androidx.compose:compose-bom:2024.12.01"))
    implementation("androidx.compose.material3:material3")
    implementation("androidx.activity:activity-compose:1.9.3")
    implementation("net.sourceforge.jexcelapi:jxl:2.6.12") { exclude(group = "log4j") }
}
