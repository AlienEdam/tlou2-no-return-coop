No Return Standalone @VERSION@

Two-PC online co-op for No Return in The Last of Us Part II Remastered, PC version 1.6.10721.105.

An idle guest can now return from a blank results board after the host leaves. Infected
finishers check contact before starting, and both PCs record more detail about rescues
and human melee. In NoReturnStandalone.ini, the guest can try HostMotionTiming=matched
to keep infected movement in time with animation (default newest). For humans, set
HumanClipLookup=stock on both PCs to try clips made for another body (default strict).

Install
1. Close the game on both PCs. Disable other co-op mods in the game folder.
2. Open PowerShell in this folder and run:
   .\Install-Standalone.ps1 -GameDirectory "<game folder>"
   The installer verifies the plugin and replaces an earlier Standalone build in place.
3. Use the same build on both PCs.

Play
1. The host starts a Standard run and waits in the hideout.
2. The guest selects JOIN RUN, types the host's LAN or private VPN IPv4 address, picks a character and confirms.
   LAN and VPN use UDP ports 28772 and 28773.
3. Both players arrive in the host's hideout and pick the encounter from the host's board.

Infected movement
EnemyCopyMotion=host is the default in NoReturnStandalone.ini. The guest follows
signed host movement for ordinary infected. Use local or puppet to select an earlier mode.
A missing, empty or unknown value selects host. Status records unknown values and
the active mode. Without fresh bound motion from the host, the guest uses local movement.
Human enemies keep their existing movement. The host can supply either guest setting.
TraceRescueSearch=1 records rescue searches. TraceFitVm=1 adds worker fit records
to the private crash and freeze journal. Both diagnostic switches default to 0.

Reports
After both games close, each game folder holds NoReturnStandalone.status.json and NoReturnStandalone.movement.json.
Attach both PCs' files from the same session to a test report.

Remove
Close the game and delete NoReturnStandalone.asi from the game folder.
