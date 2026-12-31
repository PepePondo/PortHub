-- Issues made before they named devices are written once more. The reports of the last 30 days already have them.
UPDATE problems SET written_count = -1, written_at = 0 WHERE issue IS NOT NULL AND state <> 'gone';
