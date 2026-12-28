import os

music = {
        'attack' : [
            ("SOUND:DUNE10.ADL", 7),
            ("SOUND:DUNE11.ADL", 7),
            ("SOUND:DUNE12.ADL", 7),
            ("SOUND:DUNE13.ADL", 7),
            ("SOUND:DUNE14.ADL", 7),
            ("SOUND:DUNE15.ADL", 7),
            ("SOUND:DUNE16.ADL", 7)
            ],
        'lose' : [
            ("SOUND:DUNE1.ADL", 3),
            ("SOUND:DUNE1.ADL", 4),
            ("SOUND:DUNE1.ADL", 5)
            ],
        'peace' : [
            ("SOUND:DUNE1.ADL", 2),
            ("SOUND:DUNE2.ADL", 6),
            ("SOUND:DUNE3.ADL", 6),
            ("SOUND:DUNE4.ADL", 6),
            ("SOUND:DUNE5.ADL", 6),
            ("SOUND:DUNE6.ADL", 6),
            ("SOUND:DUNE1.ADL", 6),
            ("SOUND:DUNE7.ADL", 2),
            ("SOUND:DUNE7.ADL", 3),
            ("SOUND:DUNE7.ADL", 4),
            ("SOUND:DUNE7.ADL", 6),
            ("SOUND:DUNE9.ADL", 4),
            ("SOUND:DUNE9.ADL", 5),	
            ("SOUND:DUNE10.ADL", 2),
            ("SOUND:DUNE16.ADL", 8),
            ("SOUND:DUNE17.ADL", 4),
            ("SOUND:DUNE18.ADL", 6),
            ("SOUND:DUNE19.ADL", 2),
            ("SOUND:DUNE19.ADL", 3),	
            ("SOUND:DUNE19.ADL", 4)
            ],
        'win' : [
            ("SOUND:DUNE8.ADL", 2),
            ("SOUND:DUNE8.ADL", 3),
            ("SOUND:DUNE20.ADL", 2)
            ],
        'intro' : [
            ("SOUND:DUNE0.ADL", 4),
            ("SOUND:DUNE0.ADL", 2)
            ]
        }

def _campaign_track(name, index):
    # DUNE10.XMI subsong 2 has no notes. Keep the peace theme on ADL.
    if name.startswith("SOUND:DUNE") and name.endswith(".ADL") and (name, index) != ("SOUND:DUNE10.ADL", 2):
        return name[:-4] + ".XMI", index
    return name, index


if os.getenv("DOONLUNACY_CAMPAIGN_XMI") == "1":
    music = {mode: [_campaign_track(*song) for song in songs]
             for mode, songs in music.items()}

# vim:ts=4:sw=4:et
