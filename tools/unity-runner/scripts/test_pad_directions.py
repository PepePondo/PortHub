"""Check Unity direction transitions without Android hardware or game files."""
from pathlib import Path
import subprocess
import tempfile
import unittest


class PadDirectionsTest(unittest.TestCase):
    def test_merged_inputs_and_focus_loss(self):
        source = Path(__file__).resolve().parents[1] / 'template/java/dev/porthub/unityrunner/PadDirections.java'
        with tempfile.TemporaryDirectory() as folder:
            test = Path(folder) / 'Check.java'
            test.write_text('''
package dev.porthub.unityrunner;
public class Check {
    public static void main(String[] args) {
        StringBuilder events = new StringBuilder();
        PadDirections pad = new PadDirections((i, down) ->
            events.append("WSAD".charAt(i)).append(down ? '+' : '-'));
        pad.motion(0, 0, .45f, -.15f);
        pad.motion(0, 0, .8f, 0);
        pad.motion(0, 0, .45f, 0);
        pad.motion(1, 0, 0, 0);
        pad.key(3, true);
        pad.key(3, true);
        pad.motion(0, 0, 0, 0);
        pad.key(3, false);
        pad.motion(-1, -1, 0, 0);
        pad.clear();
        pad.clear();
        pad.motion(0, 0, 0, .8f);
        pad.motion(0, 0, 0, .2f);
        if (!events.toString().equals("D+D-W+A+W-A-S+S-")) throw new AssertionError(events);
    }
}
''')
            subprocess.run(['javac', '-d', folder, str(source), str(test)], check=True)
            subprocess.run(['java', '-cp', folder, 'dev.porthub.unityrunner.Check'], check=True)
