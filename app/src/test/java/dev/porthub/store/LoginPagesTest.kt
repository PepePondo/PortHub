package dev.porthub.store

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class LoginPagesTest {
    private val done = "https://embed.gog.com/on_login_success"

    @Test fun readsTheCodeFromGogsFinalAddress() {
        assertEquals("abc-123", LoginPages.gogCode("$done?origin=client&code=abc-123"))
        assertEquals("a+b/c", LoginPages.gogCode("$done?code=a%2Bb%2Fc&origin=client"))
        // Pasted from a browser's address bar.
        assertEquals("abc", LoginPages.gogCode("  $done/?origin=client&code=abc\n"))
    }

    @Test fun aRedirectWithoutACodeIsStillTheRedirect() {
        for (url in listOf("$done?origin=client", "$done?code=", "$done?error=access_denied")) {
            assertTrue(url, LoginPages.isGogRedirect(url))
            assertNull(url, LoginPages.gogCode(url))
        }
    }

    @Test fun rejectsAddressesThatOnlyLookLikeGogs() {
        for (url in listOf(
            "http://embed.gog.com/on_login_success?code=x",
            "https://embed.gog.com.evil.example/on_login_success?code=x",
            "https://embed.gog.com@evil.example/on_login_success?code=x",
            "https://user@embed.gog.com/on_login_success?code=x",
            "https://embed.gog.com:8443/on_login_success?code=x",
            "https://embed.gog.com/on_login_success_not?code=x",
            "https://embed.gog.com/other?next=/on_login_success&code=x",
            "https://evil.example/?u=https://embed.gog.com/on_login_success?code=x",
            "abc-123", "",
        )) {
            assertFalse(url, LoginPages.isGogRedirect(url))
            assertNull(url, LoginPages.gogCode(url))
        }
    }

    @Test fun onlyAdjustsGogsOwnForm() {
        assertTrue(LoginPages.isGogForm("https://login.gog.com/auth?client_id=1"))
        for (url in listOf("http://login.gog.com/auth", "https://login.gog.com.evil.example/", "https://accounts.google.com/", "about:blank", null))
            assertFalse("$url", LoginPages.isGogForm(url))
    }

    @Test fun knowsGogsSecurityCheck() {
        assertTrue(LoginPages.isGogCheck("https://challenges.cloudflare.com/turnstile/v0/api.js"))
        assertFalse(LoginPages.isGogCheck("https://static-login.gog-statics.com/default.js"))
        assertFalse(LoginPages.isGogCheck(null))
    }

    @Test fun logsNeverHoldCodes() {
        assertEquals("https://embed.gog.com", LoginPages.forLog("$done?code=secret"))
        assertEquals("(no page)", LoginPages.forLog("data:text/html,secret"))
        assertEquals("(no page)", LoginPages.forLog(null))
    }

    @Test fun spotsAWebViewTooOldForSignIn() {
        assertTrue(LoginPages.tooOld("74.0.3729.185"))
        assertFalse(LoginPages.tooOld("80.0.3987.99"))
        assertFalse(LoginPages.tooOld("109.0.5414.123"))
        // An unknown version isn't a reason to hide the page.
        assertFalse(LoginPages.tooOld(null))
        assertFalse(LoginPages.tooOld("custom"))
    }
}
