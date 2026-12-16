package dev.porthub.ports

import org.junit.Assert.assertEquals
import org.junit.Test

class BranchChoiceTest {
    private val repo = RecipeRepository(emptyList())
    private val celeste = Recipe(
        id = "c", name = "c", apk = ApkSource(repo = "x/c"), data = DataSpec(mode = "stage"),
        steam = SteamSpec(branches = listOf("opengl", "fna")),
    )

    @Test fun picksTheFirstBranchTheGameHas() {
        assertEquals("fna", repo.chooseBranch(celeste, listOf("public", "fna")))
        assertEquals("public", repo.chooseBranch(celeste, listOf("public")))
    }

    @Test fun thePlayersChoiceComesFirstWhileTheGameHasIt() {
        val sts = celeste.copy(steam = SteamSpec(versions = listOf(VersionSpec("public", "Stable"), VersionSpec("public-beta", "Beta"))))
        val both = listOf("public", "public-beta")
        assertEquals("public", repo.chooseBranch(sts, both))
        assertEquals("public-beta", repo.chooseBranch(sts, both, "public-beta"))
        assertEquals("public-beta", repo.chooseBranch(sts, emptyList(), "public-beta"))
        assertEquals("public", repo.chooseBranch(sts, listOf("public"), "public-beta"))
        assertEquals("public", repo.chooseBranch(sts, both + "secret", "secret"))
    }

    @Test fun theFirstVersionIsWhatSetUpUses() {
        for (r in RecipeRepository.parse(java.io.File("src/main/assets/recipes.json").readText())) if (r.steam.versions.isNotEmpty()) {
            assertEquals(r.id, r.steam.branches.first(), r.steam.versions.first().branch)
            assertEquals(r.id, r.steam.versions.size, r.steam.versions.distinctBy { it.branch }.size)
        }
    }

    @Test fun unknownBranchesTryTheRecipesPreferredOne() {
        // Games Steam named only through its owned-games list have no branch list yet.
        assertEquals("opengl", repo.chooseBranch(celeste, emptyList()))
        assertEquals("public", repo.chooseBranch(celeste.copy(steam = SteamSpec()), emptyList()))
    }
}
