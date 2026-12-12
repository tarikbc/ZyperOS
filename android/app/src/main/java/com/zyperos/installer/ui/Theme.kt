package com.zyperos.installer.ui

import androidx.compose.material3.ColorScheme
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Immutable
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import eu.depau.etchdroid.R

/** Lexend in its two weights, the launcher's and the desktop installer's (res/fonts) */
val Lexend = FontFamily(
    Font(R.font.lexend_regular, FontWeight.Normal),
    Font(R.font.lexend_semibold, FontWeight.SemiBold),
)

/** One theme's colors (Design.kt's, from tools/designdef.py) as Compose colors */
@Immutable
class ZyColors(p: DesignPalette, dark: Boolean) {
    val ground = Color(p.ground)
    val surface = Color(p.surface)
    val raised = Color(p.raised)
    val edge = Color(p.edge)
    val track = Color(p.track)
    val text = Color(p.text)
    val textSoft = Color(p.textSoft)
    val textDim = Color(p.textDim)
    val accent = Color(p.accent)
    val onAccent = Color(p.onAccent)
    val accentInk = Color(p.accentInk)
    val warning = Color(p.warning)
    val ink = Color(p.ink)

    /** Text on warning as a fill (the erase's choice and button): Beard's surface, Salt & Pepper's ground */
    val onWarning = if (dark) ground else surface

    companion object {
        val Light = ZyColors(Design.light, false)
        val Dark = ZyColors(Design.dark, true)
    }
}

/**
 * Material's roles in ZyperOS's colors, for the screens drawn with Material's parts (the card's
 * check, the write and its errors), as the desktop installer's page wears them: the accent as the
 * fill of what is on, with on-accent on it; accent-ink for marks and progress (the fill's lime is
 * too light on Beard's ground); warning for what erases and what went wrong.
 */
fun zyColorScheme(dark: Boolean): ColorScheme {
    val z = if (dark) ZyColors.Dark else ZyColors.Light
    // Text on accent-ink and on warning as a fill: Beard's surface, Salt & Pepper's ground (the
    // desktop installer's on-warning)
    val onFill = if (dark) z.ground else z.surface
    val onPrimary = if (dark) z.onAccent else onFill
    return if (dark) {
        darkColorScheme(
            primary = z.accentInk, onPrimary = onPrimary,
            primaryContainer = z.accent, onPrimaryContainer = z.onAccent, inversePrimary = z.accent,
            secondary = z.textSoft, onSecondary = onFill,
            secondaryContainer = z.raised, onSecondaryContainer = z.text,
            tertiary = z.textSoft, onTertiary = onFill,
            tertiaryContainer = z.raised, onTertiaryContainer = z.text,
            background = z.ground, onBackground = z.text,
            surface = z.surface, onSurface = z.text,
            surfaceVariant = z.raised, onSurfaceVariant = z.textSoft,
            surfaceTint = z.accentInk, inverseSurface = z.text, inverseOnSurface = z.ground,
            error = z.warning, onError = onFill,
            errorContainer = z.surface, onErrorContainer = z.warning,
            outline = z.edge, outlineVariant = z.track, scrim = z.ink,
        )
    } else {
        lightColorScheme(
            primary = z.accentInk, onPrimary = onPrimary,
            primaryContainer = z.accent, onPrimaryContainer = z.onAccent, inversePrimary = z.accent,
            secondary = z.textSoft, onSecondary = onFill,
            secondaryContainer = z.raised, onSecondaryContainer = z.text,
            tertiary = z.textSoft, onTertiary = onFill,
            tertiaryContainer = z.raised, onTertiaryContainer = z.text,
            background = z.ground, onBackground = z.text,
            surface = z.surface, onSurface = z.text,
            surfaceVariant = z.raised, onSurfaceVariant = z.textSoft,
            surfaceTint = z.accentInk, inverseSurface = z.text, inverseOnSurface = z.ground,
            error = z.warning, onError = onFill,
            errorContainer = z.surface, onErrorContainer = z.warning,
            outline = z.edge, outlineVariant = z.track, scrim = z.ink,
        )
    }
}

/** Material's type in Lexend */
fun zyTypography(): Typography {
    val t = Typography()
    fun l(s: TextStyle) = s.copy(fontFamily = Lexend)
    return Typography(
        displayLarge = l(t.displayLarge), displayMedium = l(t.displayMedium), displaySmall = l(t.displaySmall),
        headlineLarge = l(t.headlineLarge), headlineMedium = l(t.headlineMedium), headlineSmall = l(t.headlineSmall),
        titleLarge = l(t.titleLarge), titleMedium = l(t.titleMedium), titleSmall = l(t.titleSmall),
        bodyLarge = l(t.bodyLarge), bodyMedium = l(t.bodyMedium), bodySmall = l(t.bodySmall),
        labelLarge = l(t.labelLarge), labelMedium = l(t.labelMedium), labelSmall = l(t.labelSmall),
    )
}
