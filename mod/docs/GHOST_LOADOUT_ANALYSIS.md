# Ghost Loadout Balance-Analyse

> Erstellt: 2026-09-08
> Stand: Loadouts v1.2 (Infiltrator / Saboteur / Spectre), Zahlen unverändert in v0.91. Checkliste offen.

---

## Energie-Budget pro Loadout

| Loadout | Start | Max | Regen | Cloak | EMP | Lockdown | Nuke | Multiscan |
|---------|-------|-----|-------|-------|-----|----------|------|-----------|
| **Infiltrator** | 80 | 100 | 4/s | 25 | 35 (25s) | 50 (20s) | — | — |
| **Saboteur** | 70 | 100 | 4/s | 25 | 25 (22s) | 35 (20s) | — | — |
| **Spectre** | 90 | 100 | 4/s | — | 35 (25s) | 50 (20s) | 85 (45s) | 30 (3s) |

---

## Kombinationsanalyse

### Infiltrator (Balanced)
- EMP + Lockdown = 85 Energy → **nicht gleichzeitig** möglich (80 Start)
- Cloak + EMP = 60 → OK; Cloak + Lockdown = 75 → OK (vor Drain)
- **Spielstil**: Taktisch, wähle zwischen CC (Lockdown) oder AoE (EMP)

### Saboteur (Energie-effizient)
- EMP + Lockdown = 60 Energy → **gleichzeitig** möglich (70 Start, 10 Rest)
- Cloak + EMP + Lockdown = 85 → erst nach ~4 s Regen (70 Start)
- **Spielstil**: Aggressive CC-Kombo, häufigere Fähigkeiten

### Spectre (High Risk/High Reward)
- Nuke allein = 85 Energy → sofort nutzbar (90 Start)
- Nuke + EMP = 120 → über Max, warten nötig
- Multiscan (30) + EMP (35) = 65 → OK; Multiscan gibt 2 s +60 % Rail-Schaden
- Kein Cloak = hohes Risiko (kein Invis-ESC)
- **Spielstil**: Alpha-Strike, Nuke-Painting, Boss-Meltdown

---

## Fein-Balancing (in v0.90 umgesetzt, in v0.91 unverändert)

### Infiltrator
- Aktuell: Solide, ausgewogen
- Empfehlung: **Keine Änderungen**

### Saboteur
- Aktuell: Stärkste CC-Kombo
- Risiko: EMP (25) + Lockdown (35) = 60 → beide CCs direkt ab Spawn (70)
- ✅ EMP-CD von 20s auf **22s** erhöht (verhindert Spam)

### Spectre
- Aktuell: Nuke sofort verfügbar (80 < 90)
- Risiko: Player spart 90 Energy, warten nur 1 Regen-Tick
- ✅ Nuke-Cost von 80 auf **85** angehoben

---

## Test-Szenarien

| # | Szenario | Erwartetes Verhalten |
|---|----------|---------------------|
| 1 | Infiltrator Wave 1 | Cloak → Ambush-Rail → EMP |
| 2 | Saboteur Wave 1 | EMP + Lockdown + 2 Schüsse Rail |
| 3 | Spectre Wave 1 | Nuke + 4 Schüsse Rail |
| 4 | Spectre Boss | Nuke-Paint → Rail-Phase → Lockdown |

---

## Playtest-Checkliste (offen seit v0.90, Stand v0.91)

Messbar mit dem Ghost-Stats-Log (`GhostStats:` in `games.log`, Auswertung
`python3 tools/ghost-stats.py`): Todesrate und Wellenzeit pro Kit, Cloak-Uptime,
Energie im Schnitt / am Cap, Fähigkeits-Einsätze, Lockdown-Trefferquote.

> Korrektur Dez 2026: Multiscan gab es in dieser Analyse auch bei Infiltrator
> und Saboteur; im Code (`Cmd_GhostMultiScan_f`) ist es Spectre-only.

- [ ] Saboteur EMP+Lockdown-Kombo in Welle 1 zu stark?
- [ ] Spectre Nuke-DPS vs Boss zu hoch?
- [ ] Infiltrator ausgewogen?
- [ ] Rumble bei Nuke-Detonation wahrgenommen?
- [ ] Gamepad-Navi in Ghost-Menüs funktioniert?
- [ ] Loadout-Wechsel (`loadout 0/1/2`) funktioniert korrekt?
- [ ] Energie-Reset beim Loadout-Wechsel korrekt?
