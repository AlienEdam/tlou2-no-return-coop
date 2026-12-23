No Return Co-op @VERSION@

Two-PC online co-op for No Return in The Last of Us Part II Remastered, PC version 1.6.10721.105.

To test which hit effect the other player sees, use the [NoReturnCoop]
section of NoReturnCoop.ini. HitSprayParticle tests the particle at impact,
HitSkinRibbon tests the ribbon on the target, and HitDripSpawner tests the drips.
All three default to 0. For each test, set one switch to 1 and the other two to 0.
Use the same values on both PCs. Swap shooters and compare what the observer sees.

In NoReturnCoopEncounters.ini, the host can set HoldoutEnemiesPerWave under
[Encounters] to a whole number from 1 to 8. A missing or invalid value uses 2.
Each eligible authored wave row repeats up to that factor within the remaining
128-slot encounter roster. Use 1 for stock counts. Both players need Holdout
scaling support. Preparation time, reinforcement timing and the kill goal stay
under the Holdout controller.

The partner's ground check now limits extreme speeds that caused crashes, and both
PCs record missing partner animations. Three optional switches default to 0. Set
PartnerClipResolve=1 to retry a missing animation on the partner. Set RescueHostDecides=1
on both PCs to let the host decide rescues. Set GrabKillRelay=1 on the host to count a
guest's lethal shot when the matching death notice arrives. With FinisherOwnsDeath=1,
a verified finishing hit can settle the enemy's health once as its animation plays.

Both PCs record details about human melee, rescue attempts, blood spray and the
partner's pose. To try the finisher changes, set these switches in NoReturnCoop.ini
on both PCs. FinisherStageFirst=1 lets a matching finisher start before the enemy's death
is settled. FinisherOwnsDeath=1 lets the victim's animation finish before a fallback
death is applied. PartnerNoEmptyPose=1 reuses a valid pose or lets the game draw the
partner when a pose is missing. All three default to 0, including after an upgrade.

An idle guest can now return from a blank results board after the host leaves. Infected
finishers check contact before starting, and both PCs record more detail about rescues
and human melee. In NoReturnCoop.ini, the guest can try HostMotionTiming=matched
to keep infected movement in time with animation (default newest). For humans, set
HumanClipLookup=stock on both PCs to try clips made for another body (default strict).

Install
1. Close the game on both PCs. Disable other co-op mods in the game folder.
2. Open PowerShell in this folder and run:
   .\Install-Coop.ps1 -GameDirectory "<game folder>"
   The installer verifies the plugin and removes the old plugin name before activation.
   It copies existing settings into [NoReturnCoop] in NoReturnCoop.ini on first upgrade.
   Keep the original INI as a backup. Without the new INI, the old one is read-only.
3. Use the same build on both PCs.

Play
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

Infected movement
EnemyCopyMotion=host is the default in NoReturnCoop.ini. The guest follows
signed host movement for ordinary infected. Use local or puppet to select an earlier mode.
A missing, empty or unknown value selects host. Status records unknown values and
the active mode. Without fresh bound motion from the host, the guest uses local movement.
Human enemies keep their existing movement. The host can supply either guest setting.

To try hybrid on both PCs, close the game and set EnemyCopyMotion=hybrid under
[NoReturnCoop] in each game's NoReturnCoop.ini. The host still places
each ordinary infected. The guest can use a verified local movement animation and
falls back to the host animation on the same draw. Set EnemyCopyMotion=host
or remove the setting on both PCs to return to default movement.

Ellie marking voice
The marking voice bank is held while a startup crash is being investigated.
If a previous build installed mods\No Return Ellie Marks.psarc, keep that
file outside the game's mods folder for this test.

Reports
After both games close, each game folder holds NoReturnCoop.status.json and NoReturnCoop.movement.json.
Attach both PCs' files from the same session to a test report.

Remove
Close the game and delete NoReturnCoop.asi from the game folder.
