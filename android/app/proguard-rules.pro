# Add project specific ProGuard rules here.
# You can control the set of applied configuration files using the
# proguardFiles setting in build.gradle.kts.
#
# For more details, see
#   http://developer.android.com/guide/developing/tools/proguard.html

# If your project uses WebView with JS, uncomment the following
# and specify the fully qualified class name to the JavaScript interface
# class:
#-keepclassmembers class fqcn.of.javascript.interface.for.webview {
#   public *;
#}

# Uncomment this to preserve the line number information for
# debugging stack traces.
#-keepattributes SourceFile,LineNumberTable

# If you keep the line number information, uncomment this to
# hide the original source file name.
#-renamesourcefileattribute SourceFile

-dontobfuscate
-keep class java.lang.ClassValue
-dontwarn reactor.blockhound.integration.BlockHoundIntegration
# Okio 1.17.6, which Lottie (lottie-compose 6.7.1) depends on, marks nullability with JSR-305's
# javax.annotation.Nullable, a compile-only annotation that is not in the app and that nothing
# reads at run time. Coil used to pull Okio 3 (pure Kotlin, no JSR-305) and OkHttp, whose own
# rules (META-INF/proguard/okhttp3.pro) say the same; without them R8 stops on the missing class.
# Square's rule for it, as OkHttp ships it: "JSR 305 annotations are for embedding nullability
# information."
-dontwarn javax.annotation.**
