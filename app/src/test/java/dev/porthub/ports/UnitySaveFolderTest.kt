package dev.porthub.ports

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class UnitySaveFolderTest {
    private fun folder(cloud: String?) = UnityBuilder.dataSaveFolder("Example_Data", cloud)

    @Test fun onlyDirectSaveFoldersAreOmitted() {
        assertEquals("save", folder("%GameInstall%Example_Data/save/"))
        assertEquals("Save", folder("%gameinstall%EXAMPLE_DATA\\Save"))
        assertNull(folder(null))
        assertNull(folder("%WinAppDataLocalLow%Example_Data/save/"))
        assertNull(folder("%GameInstall%Other_Data/save/"))
        assertNull(folder("%GameInstall%Example_Data/"))
        assertNull(folder("%GameInstall%Example_Data/Resources/save/"))
        assertNull(folder("%GameInstall%Example_Data/../"))
    }
}
