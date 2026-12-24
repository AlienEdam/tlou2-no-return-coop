No Return Co-op @VERSION@

Two-PC online co-op for No Return in The Last of Us Part II Remastered, PC version 1.6.10721.105.

Combat and rescues
Both PCs can show blood spray, streaks on the target and drips after a hit.
When both players are ready, the host decides whether a rescue can start.
The helper can approach a grab from any side and move into position. If the
guest shoots an enemy holding the host, the host can count the kill when
the shot and death report match the same enemy.

Infected finishers check contact before starting. A matching finisher can
start before the enemy dies. The finishing hit can settle the kill once
during the victim's animation.

Both PCs record missing partner animations. Retrying a missing clip and
reusing the last valid partner pose are separate options, both off by default.

In Holdout, eligible groups normally spawn twice, up to the encounter limit
of 128 enemies. The game controls preparation and reinforcement timing.
An idle guest can return from a blank results board after the host leaves.

Install
1. Close the game on both PCs. Disable other co-op mods in the game folder.
2. Open PowerShell in this folder and run:
   .\Install-Coop.ps1 -GameDirectory "<game folder>"
   The installer verifies the plugin and removes the old plugin name before activation.
3. Use the same build on both PCs.

Play
The default co-op actions are INVITE and JOIN RUN. If both PCs set JoinFlow=2,
use HOST and JOIN instead. Share the HOST code privately.

1. The host selects INVITE, shares the copied code privately and enters the hideout.
2. The guest selects JOIN RUN, types the code with its dash or pastes it, then picks a character.
   LAN and VPN players can still enter the host's IPv4 address instead.
   LAN and VPN use UDP ports 28772 and 28773.
3. Both players arrive in the host's hideout and pick the encounter from the host's board.

Direct invites and privacy
Keep the short code private. Rejoin with it for up to four hours while hosting.
Starting or resuming a run keeps a pending invite active.
Press Ctrl+C to copy a code shown by an automatic warning or service update.
The formatted code starts automatically. Confirm an undashed code with JOIN.
Select CANCEL JOIN to stop looking. An r525 guest can paste an r521 host's DH1.
For an r521 guest or a guest with blocked services, the r525 host presses
Ctrl+F in INVITE to show and copy DH1. Press Ctrl+F again for the short code.
If short invites are unavailable, send the full DH1 code. If a DR1 reply then
appears, send it back for the host to paste with Ctrl+V in the hideout.
STUN sees your public UDP endpoint. While waiting for a guest or joining,
ntfy.sh and ntfy.adminforge.de see your HTTPS source IP, timing, a derived
topic and encrypted setup messages they can cache. Peer addresses and game
ports are encrypted in those messages. The peers learn each other's endpoints.
Gameplay goes directly between the PCs. Some routers block direct connections.

Enemy movement
The host positions ordinary infected. The guest keeps movement and animation
on the same clock and uses a matching local animation when possible. If the
match fails, the guest uses the host's animation for that frame. Without a
fresh position from the host, the guest falls back to local movement.

Human enemies also follow the host's movement. They can use animations made
for another body when the game has a compatible mapping.

Ellie marking voice
The marking voice bank is held while a startup crash is being investigated.
If a previous build installed mods\No Return Ellie Marks.psarc, keep that
file outside the game's mods folder for this test.

Reports
After both games close, each game folder holds NoReturnCoop.status.json and NoReturnCoop.movement.json.
Attach both PCs' files from the same session to a test report.

Remove
Close the game and delete NoReturnCoop.asi from the game folder.
