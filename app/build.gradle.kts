plugins { id("com.android.application"); id("org.jetbrains.kotlin.android") }
android {
    namespace = "com.kasir"
    compileSdk = 34
    defaultConfig { applicationId = "com.kasir"; minSdk = 24; targetSdk = 34; versionCode = 1; versionName = "1.0" }
    signingConfigs { getByName("debug") { storeFile = file("kasir.jks"); storePassword = "android"; keyAlias = "kasir"; keyPassword = "android" } }
    compileOptions { sourceCompatibility = JavaVersion.VERSION_17; targetCompatibility = JavaVersion.VERSION_17 }
    kotlinOptions { jvmTarget = "17" }
}
dependencies { implementation("com.google.android.gms:play-services-code-scanner:16.1.0") }
