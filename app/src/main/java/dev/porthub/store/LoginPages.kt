package dev.porthub.store

import okhttp3.HttpUrl
import okhttp3.HttpUrl.Companion.toHttpUrlOrNull

/** What the sign-in screen knows about the stores' web pages. Kept free of Android classes so it can be unit tested. */
object LoginPages {
    /**
     * The oldest WebView worth trying. GOG's page runs a security check written in JavaScript that Chromium
     * understands from version 80; in version 74 GOG can't finish signing in and Epic's page stays empty.
     */
    const val MIN_WEBVIEW = 80

    /** GOG's address after signing in, which carries the one-time code. The host and path must match exactly. */
    fun isGogRedirect(url: String): Boolean = gogRedirect(url) != null

    /** The one-time code in GOG's final address; null if it's another address or has no code. */
    fun gogCode(url: String): String? = gogRedirect(url)?.queryParameter("code")?.takeIf { it.isNotBlank() }

    private fun gogRedirect(url: String): HttpUrl? = url.trim().toHttpUrlOrNull()?.takeIf {
        it.isPlainHttps() && it.host == "embed.gog.com" && it.encodedPath.trimEnd('/') == "/on_login_success"
    }

    /** GOG's own sign-in form: the only page PortHub adjusts. */
    fun isGogForm(url: String?): Boolean =
        url?.toHttpUrlOrNull()?.let { it.isPlainHttps() && it.host == "login.gog.com" } == true

    /** Cloudflare's security check on GOG's form. GOG keeps the form hidden or its Log in button off without it. */
    fun isGogCheck(url: String?): Boolean = url?.toHttpUrlOrNull()?.host == "challenges.cloudflare.com"

    private fun HttpUrl.isPlainHttps() = isHttps && port == 443 && username.isEmpty() && password.isEmpty()

    /** A page for the log: its host only, because paths and queries can hold codes. */
    fun forLog(url: String?): String = url?.toHttpUrlOrNull()?.let { "${it.scheme}://${it.host}" } ?: "(no page)"

    /** "109.0.5414.123" to 109. */
    fun majorVersion(versionName: String?): Int? = versionName?.substringBefore('.')?.trim()?.toIntOrNull()

    fun tooOld(webViewVersion: String?): Boolean = majorVersion(webViewVersion)?.let { it < MIN_WEBVIEW } == true
}
