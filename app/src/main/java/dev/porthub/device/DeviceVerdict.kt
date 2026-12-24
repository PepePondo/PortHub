package dev.porthub.device

/** The first-run guide's plain answer to "will this work here?". */
data class DeviceVerdict(val good: Boolean, val title: String, val text: String) {
    companion object {
        /** [fits]: how each game PortHub can set up fits this device. */
        fun of(fits: List<Fit>): DeviceVerdict {
            val all = fits.size
            val blocked = fits.count { it == Fit.BLOCKED }
            val doubtful = fits.count { it == Fit.LIMITED }
            val fine = all - blocked - doubtful
            val title = when {
                all == 0 -> "Your device is ready"
                fine == all -> "Your device suits every game"
                fine * 4 >= all * 3 -> "Your device suits most games"
                fine * 2 >= all -> "Your device suits many games"
                else -> "Your device suits some games"
            }
            val rest = listOfNotNull(
                "$doubtful may not work".takeIf { doubtful > 0 },
                "$blocked can't run here".takeIf { blocked > 0 },
            )
            return DeviceVerdict(
                fine * 2 >= all, title,
                (if (all == 0) "" else if (rest.isEmpty()) "Nothing PortHub knows of stops any of the $all PC games it can set up. " else "Of the $all PC games PortHub can set up, ${rest.joinToString(" and ")}. ") +
                    "Each game's page says how it fits, before anything is downloaded.",
            )
        }
    }
}
