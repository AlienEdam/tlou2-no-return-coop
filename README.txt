No Return Standalone @VERSION@

Two-PC online co-op for No Return in The Last of Us Part II Remastered, PC version 1.6.10721.105.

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

Reports
After both games close, each game folder holds NoReturnStandalone.status.json and NoReturnStandalone.movement.json.
Attach both PCs' files from the same session to a test report.

Remove
Close the game and delete NoReturnStandalone.asi from the game folder.
