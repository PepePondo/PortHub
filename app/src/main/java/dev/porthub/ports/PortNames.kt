package dev.porthub.ports

/** How ports are named and credited where the game's own title is already on the page. */
object PortNames {
    /** In brackets after a title, these say what kind of port it is, not its name. */
    private val KINDS = setOf("android", "pc", "mobile", "recompiled", "recomp", "port", "native", "arm64", "switch", "2")

    /**
     * The port's own name: "Celeste (CelesteAndroid)" is "CelesteAndroid", "Aerofoil (Glider PRO)" is "Aerofoil". A title
     * that only says "(Android)" goes by its repository. Left as it is when nothing in it is clearly the port's name.
     */
    fun short(title: String, game: String, repo: String?): String {
        val parts = Regex("""^(.+?)\s*\(([^()]+)\)$""").find(title.trim())?.groupValues
            ?: return if (Catalog.sameGame(title, game)) repo?.substringAfter('/') ?: title else title
        val (_, outer, inner) = parts
        // "(halo-ce-universal, bnunu)": the part after the comma is the author.
        val name = inner.substringBefore(',').trim()
        val kind = name.lowercase().split(' ').all { it in KINDS }
        return when {
            names(outer, game) -> if (kind) repo?.substringAfter('/') ?: title else name
            kind || names(name, game) -> outer
            else -> title
        }
    }

    /** [text] is the game's title or a usual shortening of it ("Majora's Mask", "Skyrim"). */
    private fun names(text: String, game: String): Boolean {
        val a = Catalog.normalize(text)
        val b = Catalog.normalize(game)
        return a.length >= 3 && (a in b || b.length >= 3 && a.startsWith(b)) || a.length >= 8 && b.startsWith(a.take(8))
    }

    /** The licence as the catalog has it, in words; null when it has none on record. */
    fun licence(l: CatalogLicense?): String? {
        val id = l?.spdx ?: return null
        if (id != "NOASSERTION") return id
        val note = l.note.orEmpty().lowercase()
        return if (note.isEmpty() || Regex("""^no |not declared|without a licen""").containsMatchIn(note)) "Not specified" else "Custom, see its source"
    }
}
