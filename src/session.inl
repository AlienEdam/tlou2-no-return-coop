// Two channels share the authenticated, per-attempt key. The control channel
// owns character selection and board pages. The run channel owns rules and starts.
struct BoardReader {
    boundary_graph::Graph graph{};
    world_import::Target target{};
    std::string canonical;
    Digest digest{};
    // Keep this alongside the last good digest. A partial read may already
    // have overwritten target when the cache retains the previous board.
    std::array<std::uint64_t,boundary_graph::MaxRoute> bossMaps{};
    BoardState Inspect(const LiveRun& run) {
        BoardState state{};run_settings::Board board;
        if(boss_test::requested&&joinRole==Role::Host&&boss_test::journal.Blocked(run.structure))return state;
        auto read=BytesRead;
        run_settings::Inspect(read,gameBase,run.structure,run.settings,graph,target,board);
        if(board.capture==boundary_graph::Error::None&&board.portable&&DigestFromHex(board.sha256,state.digest)) {
            state.known=true;state.encounters=board.encounters;
            canonical=std::move(board.text);digest=state.digest;
            bossMaps={};
            for(unsigned i=0;i<target.count;++i){
                const auto& v=target.encounters[i].values;
                if(v[boss_test::Mode]==4&&v[boss_test::Task]==boss_rooms::Boss)
                    bossMaps[i]=v[boss_test::Subtask];
            }
        }
        return state;
    }
};
std::shared_ptr<const HostRules> HostOffer(const LiveRun& run) {
    const auto before=NowContext();
    if(!before.readable||before.installedStructure!=run.structure)return {};
    run_settings::CustomReport report;auto read=BytesRead;
    run_settings::ReadCustom(read,gameBase,report);
    auto rules=std::make_shared<HostRules>();
    if(!report.region||NowContext()!=before||!BuildRules(run.settings.seed,run.settings.mode,run.key[1],before.preset,before.axes,
        report.regionBytes,report.choiceBytes,report.choiceCount,*rules))return {};
    return rules;
}
std::string BuildLiveStatus(const LiveStatusSample& sample){
    const auto role=sample.role;
    const auto now=sample.now;
    std::ostringstream out;
    const auto coordinator=r21_combat_coordinator::Counts();
    const auto preparation=hunted_prep::channel.Status();
    auto writeRows=[&out](const auto& rows){
        out<<"{\"first\":"<<rows.first<<",\"second\":"<<rows.second
           <<",\"firstWithPartner\":"<<rows.firstWithPartner<<",\"secondIsPartner\":"<<rows.secondIsPartner
           <<",\"secondEligible\":"<<rows.secondEligible<<",\"widthOne\":"<<rows.widthOne
           <<",\"widthTwo\":"<<rows.widthTwo<<",\"width64\":"<<rows.width64<<"}";
    };
    out<<"{\"build\":\"" NR_STANDALONE_BUILD "\",\"state\":\"running\",\"nativeGameplayValidated\":false,\"join\":"<<nj::Network::Status(sample.join)
       <<",\"role\":\""<<(role==Role::Host?"host":"guest")<<"\",\"runLive\":"<<(sample.runLive?"true":"false")
       <<",\"update\":"<<update::Status()
       <<",\"encounterSequence\":"<<sample.sequence<<",\"startsSeen\":"<<hooks.posted.count
       <<",\"entryReturnSupported\":"<<(sample.join.entryReturnSupported?"true":"false")
       <<",\"entryReturnAttempt\":"<<nj::shared.entryReturnAttempt<<",\"entryReturnCalls\":"<<nj::shared.entryReturnCalls
       <<",\"entryMenuConfirmed\":"<<nj::shared.entryMenuConfirmed
       <<",\"huntedPreparation\":{\"received\":"<<preparation.received<<",\"applied\":"<<preparation.applied
       <<",\"activeWaves\":"<<preparation.activeWaves<<"}"
       <<",\"startsSentToGame\":"<<hooks.latch.Sends()<<",\"boardImport\":"<<boardImport<<",\"boardReason\":"<<boardReason
       <<",\"seedRules\":{\"forced\":"<<hooks.rules.seedForced<<",\"applied\":"<<hooks.rules.applied
       <<",\"refused\":"<<hooks.rules.notApplied<<",\"reason\":\""<<ApplyReasonName(hooks.rules.reason.load())
       <<"\",\"requestedSeed\":"<<hooks.rules.lastSeedAsked<<",\"usedSeed\":"<<hooks.rules.lastSeedUsed<<"}"
       <<",\"activeDifficulty\":{\"changes\":"<<r16_difficulty::changes<<",\"refusals\":"<<r16_difficulty::refusals
       <<",\"previous\":"<<r16_difficulty::previous<<",\"requested\":"<<r16_difficulty::requested
       <<",\"observed\":"<<r16_difficulty::observed<<"},\"lobbySettings\":";
    lobbyComparison.Write(out);
    if(boss_test::requested&&role==Role::Host){
        out<<",\"bossTest\":";boss_test::Write(out,boss_test::journal.Last());
    }
    out<<",\"sporeClouds\":";spores::journal.Json(out);
    out<<",\"explosionStarts\":";explosion_start::journal.Json(out);
    out<<",\"enemyPlacements\":";evidence::spawns.Json(out);
    out<<",\"physicalPositionWrites\":";evidence::physical.Json(out);
    out<<",\"physicalJumps\":";evidence::jumps.Json(out);
    out<<",\"shortCodeJoin\":";nj::lobby::trace::Write(out);
    out<<",\"runSocket\":";sample.runSocket.Write(out);
    out<<",\"encounterScaling\":";const auto scope=enemies::scopeVersion.load();
    encounter_scaling::Json(out,now,role==Role::Host&&sample.runLive&&enemies::worldActive&&scope==enemies::hostCensusScope?scope:0);
    out<<",\"runProgress\":";run_progress::journal.Json(out);
    out<<",\"encounterBuddy\":";encounter_buddy::WriteStatus(out);
    out<<",\"actorScriptFrames\":"<<actors::scripts<<",\"posesApplied\":"<<actors::posesApplied<<",\"actorRefusals\":"<<actors::refused
       <<",\"cleanupRequests\":"<<actors::cleanupRequests<<",\"startWaits\":"<<startWaits<<",\"readyLocal\":"<<readySequence
       <<",\"readyPeer\":"<<peerReadySequence<<",\"startsAfterPosePause\":"<<startIssued<<",\"startTimeouts\":"<<startTimeouts<<",\"travelRemovalWaits\":"<<travelRemovalWaits
       <<",\"knowledgeSlots\":"<<[]{std::ostringstream text;knowledge_watch::watch.Write(text);return text.str();}()
       <<",\"invalidKnowledgeSlotDeferrals\":"<<knowledge_slot::declined.load(std::memory_order_relaxed)
       <<",\"partnerRebinds\":"<<actors::travelRebinds<<",\"levelReleasedPartners\":"<<actors::engineReleases<<",\"returnReleasedPartners\":"<<actors::returnReleases
       <<",\"failedBoard\":{\"heldFrames\":"<<failed_board::heldFrames.load()
       <<",\"tutorialRequests\":"<<failed_board::tutorialRetries.load()<<",\"backgroundRequests\":"<<failed_board::backgroundRequests.load()<<",\"scoreRequests\":"<<failed_board::scoreRequests.load()
       <<",\"showRequests\":"<<failed_board::showRequests.load()<<",\"focusRequests\":"<<failed_board::focusRequests.load();
    failed_board::guest_scores::WriteStatus(out,role!=Role::Host);
    out<<'}'
       <<",\"partnerBuddyNavigationSkipped\":"<<navigation::buddySkipped<<",\"partnerNavigationSkipped\":"<<navigation::playerSkipped
       <<",\"entryBarrier\":"<<sample.entryBarrier.Json(now)
       <<",\"partnerWait\":"<<partner_wait::counters.Json()<<",\"localBody\":"<<body_read::local.Json()
       <<",\"nativePlayerSecondary\":"<<animation::native_secondary::Status()
       <<",\"partnerProbeGuard\":{\"limitMps\":"<<partner_velocity::ProbeSpeedLimit
       <<",\"nonfiniteCalls\":"<<partner_velocity::nonfinite.calls.load()<<",\"nonfiniteFrames\":"<<partner_velocity::nonfinite.frames.load()
       <<",\"overspeedCalls\":"<<partner_velocity::overspeed.calls.load()<<",\"overspeedFrames\":"<<partner_velocity::overspeed.frames.load()
       <<",\"writerTrace\":"<<(partner_velocity::enabled.load()?"true":"false");
    post_anim_velocity::StopStatus(out);
    post_anim_velocity::CallerStatus(out);
    motion_guard::Status(out);
    out<<'}';
    out<<",\"partnerInputTrace\":"<<partner_input::Status();
    out<<",\"playerMovement\":"<<animation::MovementStatus()<<",\"enemies\":"<<enemies::Status();
    out<<",\"guestEnemyHits\":"<<guest_combat::Status()<<",\"meleeContacts\":"<<r17_contact::Status()
       <<",\"guestOffGuard\":"<<r20_off_guard::Status()
       <<",\"hostEnemyEvaluation\":"<<r21_enemy_evaluation::Stats()
       <<",\"hostCandidateSearch\":"<<r22_enemy_candidates::Stats()
       <<",\"hostCandidateClips\":"<<r23_enemy_clip_checks::Stats()
       <<",\"hostEnemyMeleeEvents\":"<<r24_enemy_events::Stats()
       <<",\"hostDefenderPreparation\":"<<r25_defender_snapshot::Stats()
       <<",\"hostPartnerMeleeProbe\":"<<r25_partner_probe::Stats()
       <<",\"physicalMeleePlacementReady\":"<<(PhysicalMeleePlacementReady()?"true":"false")
       <<",\"infectedNativeMeleeDraw\":"<<infected_melee_draw::Status()
       <<",\"dodgeTargetsReplaced\":"<<player_dodge::dodgeTargetsReplaced.load()
       <<",\"dodgeTargetReplacementRefusals\":"<<player_dodge::dodgeTargetReplacementRefusals.load()
       <<",\"lastDodgeTargetReplacementRefusal\":\""
       <<([]{const auto reason=player_dodge::lastDodgeTargetReplacementRefusal.load();return reason?reason:"";})()<<'"'
       <<",\"dodgeCallbackTargetsKept\":"<<player_dodge::dodge_callback::dodgeCallbackTargetsKept.load()
       <<",\"dodgeCallbackAgreed\":"<<player_dodge::dodge_callback::dodgeCallbackAgreed.load()
       <<",\"dodgeCallbackNull\":"<<player_dodge::dodge_callback::dodgeCallbackNull.load()
       <<",\"dodgeEventRetargetsInScope\":"<<player_dodge::dodge_callback::dodgeEventRetargetsInScope.load()
       <<",\"dodgeScopeRefusals\":"<<player_dodge::dodge_callback::dodgeScopeRefusals.load()
       <<",\"lastDodgeScopeRefusal\":\""<<player_dodge::dodge_callback::LastRefusal()<<'"'
       <<",\"unsignedInfectedFinishersDeferred\":"<<player_dodge::unsignedInfectedFinishersDeferred.load()
       <<",\"partnerContinuationRepairs\":"<<player_dodge::continuationsRepaired.load()
       <<",\"partnerContinuationRefusals\":"<<player_dodge::continuationsRefused.load()
       <<",\"partnerContinuationsAfterDeath\":"<<player_dodge::deadTargetContinuations.load()
       <<",\"remoteMeleeCamera\":"<<r26_melee_camera::Stats()
       <<",\"partnerMeleeLookLock\":"<<partner_melee_camera::Stats()
       <<",\"partnerGrabPrompt\":"<<partner_grab_prompt::Stats();
    out<<",\"deadlyBite\":";deadly_bite::history.Json(out);
    out<<",\"protectedInjuries\":";injuries::journal.Json(out);
    out<<",\"rescueAlignment\":"<<rescue_alignment::journal.Json()<<",\"alignmentHeaderErrors\":"<<rescue_alignment::File::headerErrors.load();
    out<<",\"rescueGrants\":";grapple_rescue::WriteGrants(out);
    out<<",\"rescueApproachCancellations\":";grapple_rescue::cancellations.Json(out);
    out<<",\"rescueSpeech\":{";speech::Counts(out);out<<'}';
    out<<",\"partnerGrappleRescue\":"<<grapple_rescue::journal.Json()
       <<",\"stunnedRunnerPrompt\":"<<stunned_runner_prompt::Stats()
       <<",\"playerHitFeedback\":"<<player_feedback::journal.Json();
    victim_camera::Status(out);
    out<<",\"downedWatch\":";downed_watch::journal.Json(out);
    out<<",\"sharedPause\":";shared_pause::channel.Json(out,shared_pause::native::installed,shared_pause::native::blocked.load(),GetTickCount64());
    out<<",\"postureTrace\":";posture_trace::journal.Json(out,posture_trace::native::installed);
    out<<",\"ownArrows\":";player_throw_arrow::journal.Json(out);
    out<<",\"enemyDetail\":";enemy_detail::journal.Json(out);
    out<<",\"healthWrites\":";health_writes::journal.Json(out,native_join::native::game);
    impact::Status(out);
    camera_history::Status(out);
    solo_rescue::Status(out);
    out<<",\"bystanderPairFrames\":"<<bystander::native::Status();
    out<<",\"infectedVisibility\":"<<rendered_native::VisibilityJson()
       <<",\"guestMeleeInputEdges\":"<<enemy_stun::meleeInputs.Json()
       <<",\"hostReceivedClickerActions\":"<<enemy_stun::signedActions.Json()
       <<",\"enemyMotion\":"<<status_writer::History(status_writer::EnemyMotion,[]{return enemy_motion::journal.Status();});
    out<<",\"finisherPresentation\":"<<finisher_presentation::ledger.Json()
     <<",\"partnerAvoidedEmpty\":"<<finisher_presentation::Gaps()
     <<",\"partnerMissingClipDetails\":"<<partner_clips::Status()
     <<",\"infectedLethalBlows\":"<<lethal_contacts::Status()
       <<",\"runnerFinisherDraws\":"<<rendered_native::runner_finish_draw::Report()
       <<",\"enemyDeathDraws\":"<<rendered_native::death_draw::Report();
    out<<",\"benchBindingFailures\":";bench::extra::failures.Json(out);
    if(bench::extra::enabled)out<<",\"extraBench\":"<<bench::extra::journal.Json();
    if(bench::trace){
        const auto& b=bench::counts;
        out<<",\"partnerBench\":{\"visits\":"<<b.visits.load()<<",\"selected\":"<<b.selected.load()
           <<",\"samples\":"<<b.samples.load()<<",\"sent\":"<<b.sent.load()<<",\"received\":"<<b.received.load()
           <<",\"spawned\":"<<b.spawned.load()<<",\"updated\":"<<b.updated.load()<<",\"removed\":"<<b.removed.load()
           <<",\"visibilityReadFailed\":"<<b.visibilityReadFailed.load()
           <<",\"suppressed\":"<<b.suppressed.load()<<",\"waiting\":"<<b.waiting.load()<<",\"refused\":"<<b.refused.load()
           <<",\"interpolated\":"<<b.interpolated.load()<<",\"toolsSpawned\":"<<b.toolsSpawned.load()
           <<",\"toolsLinked\":"<<b.toolsLinked.load()<<",\"lampOn\":"<<b.lampOn.load()
           <<",\"lampOff\":"<<b.lampOff.load()<<",\"lampWait\":"<<b.lampWait.load()
           <<",\"backpackSwapped\":"<<bench::swapSamples.load()<<",\"backpackFlagUnknown\":"<<bench::swapUnknown.load()
           <<",\"backpackFlagClear\":"<<bench::swapClear.load()<<",\"backpackHolding\":"<<bench::swapHolds.load()
           <<",\"lastWeapon\":"<<b.weapon.load()<<",\"lastMask\":"<<b.mask.load()<<'}';
    }
    out<<",\"doorSync\":{\"enabled\":"<<(doors::enabled?"true":"false")
       <<",\"published\":"<<doors::channel.published.load()<<",\"confirmedOpen\":"<<doors::channel.confirmed.load()
       <<",\"alreadyOpen\":"<<doors::channel.alreadyOpen.load()<<",\"unconfirmed\":"<<doors::channel.unconfirmed.load()<<'}'
       <<",\"chainRelease\":"<<chains::Status();
    out<<",\"playerDrawEvidence\":"<<status_writer::History(status_writer::PlayerDraws,[]{return player_draw::journal.Report();})
       <<",\"partnerBlendInputs\":"<<status_writer::History(status_writer::PartnerBlends,[]{return partner_blend::trace.Report();})
       <<",\"meleeTrace\":"<<melee_trace::Status()
       <<",\"combatObservation\":"<<combat_observation::Json()
       <<",\"woundDecisions\":"<<wound_decisions::Json()
       <<",\"combatHistory\":";
    combat_history::Status(out);
    out<<",\"recorderWindows\":";
    result_trace::WriteCounters(out,*result_trace::current.load());
    out
       <<",\"limbLoss\":"<<limb_record::Json()
        <<",\"absorbedExceptionSites\":"<<freeze::SiteTotalsJson()
<<",\"runnerOwnerContactSelections\":"<<victim_roots::ownerContactDecisions.Json()
       <<",\"runnerStrikeBindings\":"<<victim_roots::runnerBindings.Json();
    out<<",\"partnerFlashlight\":"<<partner_flashlight::Status()
       <<",\"partnerCollision\":"<<partner_collision::native::Status()
       <<",\"proneQueries\":"<<prone_query::Json()
       <<",\"downAndRevive\":"<<coop_revive_game::Status(now)
       <<",\"enemyPings\":"<<enemy_ping_game::counts.Json()<<",\"voiceWheel\":"<<voice_wheel::native::Status()<<",\"enemyPingTiming\":";
    enemy_ping::channel.Timing().Write(out);
    out<<",\"enemyWeapons\":"<<enemy_weapons::journal.Json()
       <<",\"enemyGunfire\":"<<enemy_shots::journal.Json()
       <<",\"hitVisuals\":"<<hit_visuals::channel.Json()
       <<",\"hitCandidates\":"<<hit_candidates::Json()
       <<",\"hitSprayFrameRefusals\":"<<hit_spray_refusals::journal.Json()
       <<",\"hitVisualEmitters\":"<<hit_visuals::EmitterStatus();
    out<<",\"enemyWoundEffects\":"<<enemy_wounds::channel.Json()
       <<",\"gunshotTrace\":"<<gunshot_trace::journal.Json()
       <<",\"enemyWoundNative\":"<<enemy_wound_native::Status()
       <<",\"enemyWoundBlood\":"<<enemy_wound_surface::Status()
       <<",\"playerGunfire\":"<<player_shots::channel.Status()<<player_throw_native::StatusFields()
       <<",\"molotovImpacts\":"<<player_throw_impact::Status()
       <<",\"flamethrower\":"<<player_fire_flame::Status()
       <<",\"continuousFire\":"<<continuous_fire::Status()
       <<",\"staticBulletImpacts\":"<<player_shot_surface::Status();
    out<<",\"dodgeChallengeObservationReady\":"<<(dodge_challenge::installed?"true":"false")
       <<",\"dodgeChallengeCredits\":"<<dodge_challenge::credits.Json()
       <<",\"assaultTimers\":"<<assault_clock::clocks.Json()
       <<",\"assaultWaves\":"<<assault_waves::journal.Json()
       <<",\"captureEvents\":"<<capture_events::journal.Json()
       <<",\"captureCount\":"<<capture_count::counter.Json()
       <<",\"encounterOutcome\":"<<encounter_outcome::journal.Json()
       <<",\"statisticsSection\":"<<scoreboard::section::trace.Json()
<<",\"assaultDirector\":"<<assault_director::director.Json()
       <<",\"waveOneTest\":"<<wave_test::Json()
  <<",\"assaultManagerBindings\":"<<assault_director::script::overlay.activated.load()
       <<",\"assaultManagerRefusals\":"<<assault_director::script::overlay.refused.load()
       <<",\"assaultManagerReady\":"<<(assault_director::managerReady.load()?"true":"false")
       <<",\"hostCandidateLeaves\":"<<r24_enemy_leaves::Stats()
       <<",\"combatCoordinator\":{\"stockDefaultObserved\":"<<coordinator.stockOne<<",\"hostTwo\":"<<coordinator.hostTwo
       <<",\"beforePairTwo\":"<<coordinator.beforePairTwo<<",\"guestTwo\":"<<coordinator.guestTwo
       <<",\"afterPairTwo\":"<<coordinator.afterPairTwo<<",\"alternateModeObserved\":"<<coordinator.stockAlternate
       <<",\"cursorTwo\":"<<coordinator.cursorTwo<<",\"cursorWidth\":"<<coordinator.cursorWidth
       <<",\"cursorMissing\":"<<coordinator.cursorMissing<<",\"cursorAccessor\":"<<coordinator.cursorAccessor
       <<",\"cursorChanged\":"<<coordinator.cursorChanged<<",\"cursorUnknownGame\":"<<coordinator.cursorUnknownGame
       <<",\"indexTwoValidated\":"<<coordinator.indexTwoValidated<<",\"indexTwoRefused\":"<<coordinator.indexTwoRefused
       <<",\"cursorOwnership\":"<<coordinator.cursorOwnership<<",\"startupRegistry\":{\"readable\":"
       <<(coordinator.startupRegistry.readable?"true":"false")<<",\"managerPresent\":"<<(coordinator.startupRegistry.managerPresent?"true":"false")
       <<",\"declared\":"<<coordinator.startupRegistry.declared<<",\"inspected\":"<<coordinator.startupRegistry.inspected
       <<",\"one\":"<<coordinator.startupRegistry.one<<",\"two\":"<<coordinator.startupRegistry.two
       <<",\"extended\":"<<coordinator.startupRegistry.extended<<",\"unresolved\":"<<coordinator.startupRegistry.unresolved<<"}"
       <<",\"hostRows\":";writeRows(coordinator.hostRows);out<<",\"guestRows\":";writeRows(coordinator.guestRows);
    out<<"},\"pairedMelee\":"<<paired_melee::channel.Status()
       <<",\"runnerPractice\":"<<practice::Status()
       <<",\"runnerTrace\":"<<runner_trace::Status()
       <<",\"equipment\":{\"lastResult\":"<<static_cast<unsigned>(equipment::lastResult.load())<<",\"confirmed\":"<<equipment::confirmed
       <<",\"grants\":"<<equipment::grants<<",\"draws\":"<<equipment::draws<<",\"holsters\":"<<equipment::holsters
       <<",\"preloadChecks\":"<<equipment::preloadChecks.load()<<",\"contextFault\":"<<(equipment::contextFault.load()?"true":"false")<<"}"<<equipment::CarryStatus()<<equipment::owner_inventory::Status()<<inventory_trace::Status()
       <<",\"supplyDrop\":{\"stockSpawns\":"<<world_resources::supply::matched.load()
       <<",\"deferredMatched\":"<<world_resources::supply::deferred.load()
       <<",\"pendingOverwritten\":"<<world_resources::supply::overflow.load()<<"}"
       <<",\"partnerMovesFollowed\":"<<navigation::partnerMoves<<",\"partnerNavigationCachesDropped\":"<<navigation::cachesDropped
       <<",\"missingCameraHudRoots\":"<<hud::missingCameraRoots<<",\"localHudCleanupsPrevented\":"<<hud::cleanupPreserved
       <<",\"emptyLandingSelections\":"<<std::atomic_ref(emptyLandingSelections).load()
       <<",\"missingInteractionReceivers\":"<<std::atomic_ref(StandaloneMissingPrompts).load()
       <<",\"emptyLayerPlaybackQueries\":"<<std::atomic_ref(StandaloneEmptyLayerPlaybacks).load(std::memory_order_relaxed)
       <<",\"emptyEncounterActorEntries\":"<<std::atomic_ref(StandaloneEmptyActorEntries).load()<<",\"missingWidgetRoots\":"<<hud::missingWidgetRoots
       <<",\"movementStateFramesSent\":"<<tw_state::frames.stateSent<<",\"movementCmdFramesSent\":"<<tw_state::frames.commandsSent
       <<",\"movementStateFramesReceived\":"<<tw_state::frames.stateReceived<<",\"movementCmdFramesReceived\":"<<tw_state::frames.commandsReceived
       <<",\"movementFramesEvicted\":"<<tw_state::frames.dropped<<",\"movementOneWayMs\":"<<tw_state::frames.oneWayMs.load()
       <<",\"animationCaptured\":"<<tw_state::frames.submitted<<",\"animationSent\":"<<tw_state::frames.commandsSent
       <<",\"animationReceived\":"<<tw_state::frames.commandsReceived<<",\"animationApplied\":"<<animation::applied
       <<",\"animationRigRefusals\":"<<animation::rigRejected<<",\"animationCaptureRefusals\":"<<animation::captureRefused<<",\"frameCost\":";
    sample.frameCost.Write(out);
    out<<",\"actionGroupStability\":";action_group::Status(out);
    out<<",\"processActivity\":";process_activity::Write(out,process_activity::Latest());
    if(role==Role::Host){out<<",\"hostFrameCosts\":";host_frame::journal.Write(out,GetTickCount64());}
    if(role==Role::Host){out<<",\"hostHangWatchdog\":";host_hang::watchdog.WriteStatus(out);}
    if(role==Role::Host){out<<",\"humanFireDecisions\":";human_fire::journal.Write(out);out<<",\"humanCover\":";human_cover::journal.Json(out);}
    if(human_state::enabled.load(std::memory_order_relaxed)){
        out<<",\"humanTargetChoices\":"<<runner_approach::humanTargets.Json(true);
        out<<",\"humanTargetDecisions\":";
        runner_approach::humanDecisions.Write(out);
        std::uintptr_t manager{};std::int32_t preset{-1};
        if(!nr_enemy::Read(enemies::base+0x4250bb0,manager)||!manager||
           !nr_enemy::Read(manager+r16_difficulty::ActivePreset,preset))preset=-1;
        out<<",\"partnerFire\":{\"difficultyPreset\":"<<preset<<",\"hits\":"<<partner_fire::hitsNoted
           <<",\"heard\":"<<partner_fire::heardNoted<<'}';
    }
    if(runner_approach::enabled.load(std::memory_order_relaxed))out<<",\"runnerApproach\":"<<runner_approach::journal.Json();
    pin_audit::worker.Status(out,sample.pinAuditComplete);
    out<<",\"playerFaceStreams\":"<<r97_players::FaceStreamStatus()<<",\"partnerBodyStreams\":"<<r97_players::BodyStreamStatus();
    out<<",\"partnerHeadPose\":"<<r97_players::HeadPoseStatus();
    out<<",\"hideoutPositions\":"<<hideout_positions::journal.Json();
    out<<",\"playerTraversal\":";player_traversal::Write(out,player_traversal::journal.Read(false),false);
    out<<",\"playerTraversalFile\":{\"batches\":"<<player_traversal::journal.Batches()<<",\"writeFailures\":"<<player_traversal::journal.WriteErrors()<<'}';
    out<<",\"playerRootOwnership\":"<<tw_player_root_owner::Status()<<",\"playerMovementTraceSummary\":"<<tw_trace::tape.Summary()
       <<",\"statusWriter\":"<<status_writer::Json()<<"}";
    return StampSnapshot(std::move(out).str());
}
void NetworkLoop(std::optional<Udp>& transport,std::uint16_t basePort,bool internetEnabled,bool statusEnabled,std::jthread& shieldWriter) {
    melee_trace::workerThread=GetCurrentThreadId();
    freeze::Thread(freeze::Role::Network);
    NetCounters counters;
    ground_probe::GuestWaveWatch guestFreeze;
    encounter_scaling::Channel scaling;
    std::uint64_t lastResourceSend{};
    std::uint64_t lastLootSend{};
    FrameCost frameCost;
    entry_wait::Controller entryBarrier;
    auto reader=std::make_unique<BoardReader>();
    BoardCache cache;BoardKey offerKey{};
    std::shared_ptr<const HostRules> offer,received;
    std::shared_ptr<const Signer> signer,scoreSigner;
    scoreboard::ResultLease scoreLease;
    PairedRunAddress scorePeer{};
    std::unique_ptr<Session> session;
    PairedRunAddress peer{};
    std::uint32_t epoch{},seenStart{},boundStart{};
    std::uint64_t boundAttempt{};
    std::uint64_t lastReport{},offerAt{},offerId{},receivedId{};
    unsigned reportedStart{};
    Role role=Role::Host;
    bool traceWasPresent=false;
    std::jthread diagnosticWorker;
    struct GatewayState {std::atomic<bool> board{},canHost{true};};
    auto gatewayState=std::make_shared<GatewayState>();
    struct WindowThread {
        HANDLE handle{};
        ~WindowThread(){if(handle)CloseHandle(handle);}
        bool Ended(){
            if(!handle&&nj::internet::menuOpen.load()){
                DWORD owner{};const auto thread=GetWindowThreadProcessId(GetForegroundWindow(),&owner);
                if(thread&&owner==GetCurrentProcessId())handle=OpenThread(SYNCHRONIZE,FALSE,thread);
            }
            const bool ended=handle&&WaitForSingleObject(handle,0)==WAIT_OBJECT_0;
            if(ended){
                status_quit::Request();
                if(auto* r=exit_receipt::current.load())r->windowEnded=GetTickCount64();
            }
            return ended;
        }
    } windowThread;
    try {
        if(recording::options.Freeze())diagnosticWorker=std::jthread([folder=statusPath.parent_path()](std::stop_token stop){
            try {host_hang::watchdog.Run(stop,folder,nj::native::PauseState);}
            catch(const std::exception&){host_hang::watchdog.WorkerError(ERROR_UNHANDLED_EXCEPTION);}
        });
    } catch(const std::system_error& error) {
        host_hang::watchdog.WorkerError(static_cast<DWORD>(error.code().value()));
    }
    // A timed-out file call may return after the network loop has ended.
    // Keep every writer-owned field alive with its callbacks.
    struct Recorder {
        std::atomic<bool> finishing{},flushMovement{};
        std::uint64_t heightRevision{},heightSavedAt{};
        bool savedLastReport{};
        status_writer::Publication publication;
    };
    auto recorder=std::make_shared<Recorder>();
    status_writer::Requests<LiveStatusSample> reports;
    const auto folder=statusPath.parent_path();
    const snapshots::Owner snapshotOwner{GetCurrentProcessId(),freeze::Birth(GetCurrentProcess())};
    const auto writerPath=snapshots::Named(folder,"NoReturnCoop.writer",snapshotOwner);
    recorder->publication.recovery=snapshots::Named(folder,"NoReturnCoop.recovery",snapshotOwner);
    auto buildReport=[folder,recorder,statusEnabled](const LiveStatusSample& sample){
        if(result_trace::Expired()||(result_trace::Closing()&&statusEnabled))return;
        recorder->savedLastReport=false;
        freeze::Thread(freeze::Role::Status);
        const auto begin=status_writer::Micros();
        host_hang::journal.statusBegin.store(GetTickCount64(),std::memory_order_relaxed);
        if(sample.role==Role::Host)host_frame::journal.Status(true,host_frame::Now);
        std::string text;
        try{
            if(recording::options.any){
                if(trace_options::wave||trace_options::placement)wave_trace::Flush(folder);
                text=BuildLiveStatus(sample);
            }else text=StampSnapshot(recording::Compact(sample.runLive,sample.role==Role::Host,sample.sequence));
        }
        catch(...){
            if(sample.role==Role::Host)host_frame::journal.Status(false,host_frame::Now);
            host_hang::journal.statusEnd.store(GetTickCount64(),std::memory_order_relaxed);
            throw;
        }
        if(sample.role==Role::Host)host_frame::journal.Status(false,host_frame::Now);
        status_writer::Note(status_writer::stats.buildUs,status_writer::stats.buildPeakUs,status_writer::Micros()-begin);
        host_hang::journal.statusEnd.store(GetTickCount64(),std::memory_order_relaxed);
        ++status_writer::stats.refreshes;
        if(result_trace::Expired())return;
        recorder->savedLastReport=recorder->publication.Save(launchStatusPath,statusPath,text,sample.now);
    };
    auto flushFiles=[folder,recorder,writerPath,statusEnabled]{
        if(!recording::options.any||result_trace::Expired())return;
        if(result_trace::Closing()){
            // The helper owns the exit receipt. Never start another large
            // status snapshot or synchronous disk flush during shutdown.
            result_trace::Exit("flush start");
            if(history_log::archive)combat_history::Flush(folder,true);
            if(!result_trace::Expired()&&camera_history::enabled)camera_history::Flush(folder,true);
            if(!result_trace::Expired()&&recording::options.Motion())enemy_motion::Flush(folder);
            if(!result_trace::Expired()&&recording::options(L"TraceInfectedBinding"))infected_binding::Flush(folder);
            if(!result_trace::Expired()&&recording::options(L"TracePlayerMovement"))player_traversal::Flush(folder);
            if(!result_trace::Expired()&&rescue_alignment::enabled)rescue_alignment::Flush(folder);
            result_trace::Exit(result_trace::Expired()?"flush deadline":"flush returned");
            return;
        }
        const auto now=GetTickCount64();
        if(!recorder->finishing&&rescue_alignment::enabled)rescue_alignment::Flush(folder);
        const bool leaving=recorder->flushMovement.exchange(false);
        std::string trace;
        bool host{};
        const bool due=player_traversal::journal.Revision()!=recorder->heightRevision&&(leaving||now-recorder->heightSavedAt>=4000);
        if(recording::options(L"TracePlayerMovement")&&(tw_trace::tape.TakeJson(trace,now,leaving,&host)||due)){
            if(trace.empty())trace=tw_trace::tape.Json(&host);
            const auto heights=player_traversal::journal.Read(false);
            std::ostringstream document;document.imbue(std::locale::classic());
            document<<"{\"build\":\"" NR_STANDALONE_BUILD "\",\"role\":\""<<(host?"host":"guest")
                    <<"\",\"playerMovementTrace\":"<<trace<<",\"playerTraversal\":";
            player_traversal::Write(document,heights,false);document<<'}';
            if(SaveFile(movementPath,StampSnapshot(document.str()))){recorder->heightRevision=heights.revision;recorder->heightSavedAt=now;}
            else tw_trace::tape.RetrySave();
        }

        static std::uint64_t savedSpeech{},speechAt{};
        const auto revision=speech::written.load();
        if(speech::recordFile&&savedSpeech!=revision&&(leaving||now-speechAt>=4000)){
            speechAt=now;
            const auto speechText=speech::Snapshot();
            if(!speechText.empty()){
                if(SaveFile(speechPath,StampSnapshot(speechText)))savedSpeech=revision;
                else ++speech::saveErrors;
            }
        }
        if(result_trace::Expired())return;
        runner_trace::Flush(GetTickCount64());
        if(recording::options.Motion())enemy_motion::Flush(folder);
        if(recording::options(L"TraceInfectedBinding"))infected_binding::Flush(folder);
        if(camera_history::enabled)camera_history::Flush(folder,recorder->finishing.load());
        if(history_log::archive)combat_history::Flush(folder,recorder->finishing.load());
        if(trace_options::wave||trace_options::placement)wave_trace::Flush(folder);
        if(recording::options(L"TracePlayerMovement"))player_traversal::Flush(folder);
        if(result_trace::Expired())return;
        melee_trace::checkpoint.Save(melee_trace::mappedPath,melee_trace::memory.load(),now,recorder->finishing.load());
        std::ostringstream health;
        health<<"{\"tick\":"<<now<<",\"periodic\":"<<statusEnabled<<",\"ending\":"<<recorder->finishing.load()
              <<",\"writer\":"<<status_writer::Json()<<",\"status\":";
        recorder->publication.Describe(health);
        health<<",\"melee\":";melee_trace::checkpoint.Write(health);health<<'}';
        status_writer::Write(writerPath,StampSnapshot(health.str()));
    };
    const bool writerStarted=reports.Start(buildReport,flushFiles,[]{++status_writer::stats.failedBuilds;});
    status_writer::running=writerStarted;
    if(!writerStarted)++status_writer::stats.failedBuilds;
    bool lastRunLive{};
    LiveStatusSchedule schedule(statusEnabled);
    auto requestReport=[&](std::uint64_t now,bool runLive,bool present,std::uint64_t captureUs){
        const auto begin=status_writer::Micros();
        auto& sample=reports.Next();
        if(transport)sample.runSocket=transport->trace;
        sample.CaptureWorker(now,role,runLive,session?session->CurrentSeq():0,present,frameCost,entryBarrier,pin_audit::worker.audited);
        if(writerStarted){
            if(reports.Publish())++status_writer::stats.superseded;
        }else{
            // Used only on clean shutdown after transport has stopped.
            buildReport(sample);
        }
        status_writer::Note(status_writer::stats.requestUs,status_writer::stats.requestPeakUs,captureUs+status_writer::Micros()-begin);
    };
    // Arm after the reporter exists. Completion precedes unrelated worker joins.
    nj::internet::leaseFile=(folder/L"NoReturnCoop.ports").wstring();
    status_quit::waitGateway=nj::setup::enabled&&internetEnabled?&nj::internet::hosted:nullptr;
    status_quit::Workers workers;
    auto finishStatus=[&]{
        if(recorder->finishing.exchange(true))return;
        camera_history::Close();
        combat_history::CloseAdmission();
        shieldWriter.request_stop();
        infected_history::Stop();
        recorder->flushMovement.store(true);
        if(result_trace::Closing()){
            result_trace::Exit("network stop");
            workers.lobby.request_stop();workers.resolver.request_stop();workers.gateway.request_stop();
            diagnosticWorker.request_stop();
            rescue_alignment::journal.Stop();
            // Quiet mode still gets a best-effort terminal request. The
            // periodic writer already has a snapshot. No synchronous retry.
            if(!statusEnabled&&writerStarted&&schedule.NeedsFinal()&&!result_trace::Expired()){
                std::unique_lock lock(nj::shared.mutex,std::try_to_lock);
                if(lock){
                    reports.Next().join=nj::network.CaptureStatusLocked();
                    lock.unlock();
                    requestReport(GetTickCount64(),lastRunLive,false,0);
                }
            }
            const bool saved=reports.Stop(true);
            status_writer::running=false;
            if(saved)status_quit::Completion::Reported();
            result_trace::Finish(shieldWriter,"shield writer");
            result_trace::Finish(diagnosticWorker,"watchdog");
            return;
        }
        if(schedule.NeedsFinal()){
            // Transport has ended. Drain one final collector report even in A/B mode.
            {std::lock_guard lock(nj::shared.mutex);reports.Next().join=nj::network.CaptureStatusLocked();}
            requestReport(GetTickCount64(),lastRunLive,false,0);
        }
        if(!writerStarted)flushFiles();
        reports.Stop();
        // Publication is only a request. Retry a failed terminal write after the
        // consumer joins, when no other status formatter can duplicate the write.
        if(!recorder->savedLastReport){
            auto& sample=reports.Next();
            {std::lock_guard lock(nj::shared.mutex);sample.join=nj::network.CaptureStatusLocked();}
            if(transport)sample.runSocket=transport->trace;
            sample.CaptureWorker(GetTickCount64(),role,lastRunLive,session?session->CurrentSeq():0,false,
                                 frameCost,entryBarrier,pin_audit::worker.audited);
            buildReport(sample);
        }
        status_writer::running=false;
        status_quit::Completion::Reported();
        rescue_alignment::journal.Stop();
        if(rescue_alignment::enabled)rescue_alignment::Flush(folder);
        result_trace::Finish(shieldWriter,"shield writer");
    };
    if(!status_quit::Arm(reinterpret_cast<void**>(gameBase+retail::ExitProcessImport),
                                         reinterpret_cast<void**>(gameBase+retail::TerminateProcessImport),
                         statusEnabled,rescue_alignment::enabled.load(),shield_trace::enabled.load()))
        ++status_writer::stats.failedBuilds;
    status_quit::Watch exitWatch;
    exitWatch.Refresh(GetTickCount64());
    if(!transport){
        // With automatic reporting configured, leave both ports unbound
        // until the first request for networking or the end of startup.
        // This worker never checks or waits for helper progress.
        const auto begin=GetTickCount64();
        ULONGLONG first{};
        while(nj::network.Idle()&&standalone::reports::observing.load()&&
              !status_quit::requested.load()&&!windowThread.Ended()){
            const auto now=GetTickCount64();
            exitWatch.Refresh(now);
            const auto menu=standalone::reports::startup.tick.load();
            auto* channel=standalone::reports::capture.load();
            if(!channel||!channel->allowed.load()||now-begin>=90000)break;
            if(menu&&!first)first=now;
            if(first&&now-first>=30000)break;
            channel->PublishWindow(menu,nj::networkActivity,now);
            if(channel->uploadWindow.load()==standalone::reports::Capture::Closed)break;
            host_hang::journal.networkBeat.store(now,std::memory_order_relaxed);
            melee_trace::DrainProtected();
            if(pin_audit::worker.AuditDue(now))lastReport=0;
            Sleep(10);
        }
        if(workers.Stopping(windowThread.Ended())){finishStatus();return;}
        if(!nj::network.OpenListeners(transport,AnyAddress(static_cast<unsigned>(basePort)+1))){
            nj::network.LatePortFailure();callbacksReady=false;
            finishStatus();
            State("join_port_unavailable");return;
        }
    }
    if(workers.Stopping(windowThread.Ended())){finishStatus();return;}
    try {
        workers.lobby=std::jthread([](std::stop_token stop){
            try {nj::lobby::Serve(stop);}
            catch(const std::exception&){nj::lobby::workerUnavailable=true;}
        });
    } catch(const std::system_error&){nj::lobby::workerUnavailable=true;}
    auto& udp=*transport;
    // Give SOAP its own network worker. The menu, ordinary UDP pump and paired animation never wait on the router.
    nj::direct::service.socket=udp.NativeSocket();
    try {
        workers.resolver=std::jthread([](std::stop_token stop){
            try {nj::direct::service.dns.Run(stop);}
            catch(const std::exception&){nj::direct::service.dns.unavailable=true;}
        });
    } catch(const std::system_error&){nj::direct::service.dns.unavailable=true;}
    try {
        workers.gateway=std::jthread([gatewayState,basePort,internetEnabled](std::stop_token stop){
            nj::internet::Serve(stop,basePort,internetEnabled,gatewayState->board,gatewayState->canHost);
        });
    } catch(const std::system_error&) {
        if(nj::setup::enabled)nj::setup::gatewayFailed=true;
        auto result=std::make_shared<nj::internet::Snapshot>();result->state=nj::internet::State::Unavailable;
        nj::internet::published.store(std::move(result));
    }
    for(;;) {
        if(status_quit::requested.load(std::memory_order_acquire)||windowThread.Ended())break;
        melee_trace::DrainProtected();
        const auto entered=GetTickCount64();
        limb_record::NetworkBatch wireEvidence(entered);
        if(pin_audit::worker.AuditDue(entered))lastReport=0;
        host_hang::journal.networkBeat.store(entered,std::memory_order_relaxed);
        exitWatch.Refresh(entered);
        const auto now=nj::network.Before(entered);
        const bool directSocket=nj::network.WantsDirectSocket();
        udp.DirectFilterForSocket(directSocket?nj::FilterDirect:nullptr);
        join_flow::PairingView view;
        const auto nextRole=nj::network.Client()?Role::Join:Role::Host;
        gatewayState->canHost=nextRole==Role::Host;
        gatewayState->board=gatewayState->canHost.load()&&nj::network.HostingBoardOpen();
        const bool readPairing=join_flow::ReadPairing(&NoReturnJoinPairing,view);
        if(!readPairing||!view.paired)r21_combat_coordinator::admission.Clear();
        if(readPairing&&view.valid&&(!session||view.epoch!=epoch||role!=nextRole)) {
            guestFreeze={};
            freeze::Encounter(0,now);
            host_hang::journal.SetEncounter(0,now);
            r21_combat_coordinator::admission.Clear();
            epoch=view.epoch;role=nextRole;joinRole=role;signer.reset();peer={};
            scaling.NewAttempt();encounter_scaling::effective.Set({},0);
            boundStart=0;boundAttempt=0;boss_setup::entry.Publish({},0,now);
            boss_setup::departure.Publish({});arcade::arrivals.Link();theater::arrivals.Link({},0,false,1,0,true);
            boss_schedule::channel.Link();
            guest_combat::Clear();enemies::Clear();enemies::Configure(role==Role::Host);
            received.reset();activeRules.store({});offer.reset();offerKey={};offerAt=offerId=receivedId=0;
            seenStart=hooks.posted.count.load();hooks.latch.Cancel();actors::encounterStart=0;
            session=std::make_unique<Session>(role,RandomBoot());
            session->AdvertiseSharedResources(world_resources::native::image!=0);
            if(view.paired&&peer.Configure(view.peerIp,view.peerBridgePort,role)) {
                scoreLease={};scoreSigner.reset();scoreboard::ledger.Forget();
                signer=std::make_shared<Signer>(view.key);enemies::Pair(view.key);guest_combat::channel.Pair(view.key);host_wounds::channel.Pair(view.key);
            }
        }
        if(auto directPeer=nj::network.DirectPeer();view.paired&&signer&&directPeer.port){
            peer.value.sin_family=AF_INET;peer.value.sin_addr.s_addr=htonl(directPeer.ip);peer.value.sin_port=htons(directPeer.port);
        }
        const bool shotPair=readPairing&&view.paired&&signer&&session&&session->PeerPresent(now)&&!session->SameRole();
        const bool shotHost=role==Role::Host;
        player_shots::channel.SetContext(shotPair?nj::network.PlayerShotContext(shotHost?session->Boot():session->PeerBoot(),
            shotHost?session->PeerBoot():session->Boot(),shotHost,now):player_shots::Context{},now,
            shotPair&&session->SupportsShotPairing(),shotPair&&session->SupportsShotTrails());
        breakables::SetRoom(shotPair,now);
        if(chains::enabled)chains::channel.Bind(shotPair?breakables::BoundSeat(player_shots::channel.BoundBodies(),now):breakables::Seat{});
        if(doors::enabled)doors::channel.Bind(shotPair?breakables::BoundSeat(player_shots::channel.BoundBodies(),now):breakables::Seat{});
        const bool admitted=readPairing&&view.paired&&signer&&session;
        if(scoreSigner&&!scoreLease.Allows(scoreboard::ledger.View().room,now)){scoreSigner.reset();scoreLease={};}
        const auto ingress=admitted?&peer:scoreSigner?&scorePeer:nullptr;
        udp.SelectIngress(ingress,epoch,admitted);
        if(!session){Sleep(20);continue;}
        session->AdvertisePairOwner(guest_combat::paired_hit::Enabled());
        session->AdvertiseEncounterSpawn(encounter_spawn::available);
        session->AdvertisePreparation(hunted_prep::enabled&&!nj::practiceProfile);
        const auto run=ReadRun();
        lastRunLive=run.live;
        standalone::reports::Status(role==Role::Host,run.live,static_cast<unsigned>(session->CurrentSeq()));
        encounter_scaling::HuntedEncounter::Key huntedRoom{};
        bool leaveRoom=false,pauseTogether=false;
        std::uint64_t attempt{},bossMap{};
        bool leavingBoss{};
        {
            nj::Place place;nj::Scene scene;
            {std::lock_guard lock(nj::shared.mutex);place=nj::shared.local.place;scene=nj::shared.local.scene;
             attempt=nj::shared.flow.Attempt();leavingBoss=nj::shared.leavePending||nj::shared.resetPending;}
            if(scene==nj::Scene::Encounter&&place.start==session->CurrentSeq()&&
               place.node==boss_rooms::Boss&&boss_setup::HealthRoom(place.sub))
                bossMap=place.sub;
            const bool host=role==Role::Host;
            leaveRoom=scene==nj::Scene::Menu||scene==nj::Scene::Hub||scene==nj::Scene::Loading||nj::practiceProfile;
            if(run.live&&scene==nj::Scene::Encounter)huntedRoom={run.settings.seed,place.node,place.sub,place.start};
            const auto room=run.live&&scene==nj::Scene::Encounter?
                world_resources::Room{run.settings.seed,place.node,place.sub,place.start}:world_resources::Room{};
            const world_resources::Pair boots{host?session->Boot():session->PeerBoot(),host?session->PeerBoot():session->Boot()};
            const bool matching=admitted&&session->PeerPresent(now)&&!session->SameRole()&&
                session->Following()&&place.start==session->CurrentSeq();
            const auto start=session->CurrentSeq();
            const hunted_prep::Room preparation{boots.host,boots.guest,place.sub,start,enemies::book.TrialEpoch()};
            const hunted_prep::Observation observation{readPairing&&view.valid,run.live,scene==nj::Scene::Encounter,
                run.ended||scene==nj::Scene::Hub||scene==nj::Scene::Menu||nj::practiceProfile,place.node,place.start};
            hunted_prep::channel.Route(preparation,host,session->SupportsPreparation(),matching,observation.Read(preparation));
            const bool playing=run.live&&(scene==nj::Scene::Hub||scene==nj::Scene::Encounter);
            shared_pause::channel.Link({boots.host,boots.guest,host});
            pauseTogether=playing&&admitted&&session->PeerPresent(now)&&!session->SameRole()&&!nj::practiceProfile;
            world_resources::Link(room,boots,host,session->SupportsSharedResources(),matching,
                                  scene==nj::Scene::Hub||scene==nj::Scene::Menu,shotPair&&session->SupportsSharedResources());
        }
        auto inspect=[&]{return reader->Inspect(run);};
        auto fresh=[&]{return cache.Update(now,run.live,run.key,true,inspect);};
        cache.Update(now,run.live,run.key,false,inspect);
        if(role==Role::Host) {
            if(!run.live){offer.reset();offerKey={};offerAt=offerId=0;}
            else if((!offer||offerKey!=run.key)&&now-offerAt>=250){
                offerAt=now;offer=HostOffer(run);offerId=offer?RulesId(*offer):0;offerKey=run.key;
            }
            if(session->RulesId()!=offerId)session->OfferRules(offerId);
        }
        auto linkScaling=[&]{
            encounter_scaling::activeRuleScope=enemies::worldActive?enemies::scopeVersion.load():0;
            const bool capable=encounter_scaling::CanApplyRules();
            session->AdvertiseEncounterScaling(capable);
            scaling.Update(*session,admitted,nj::practiceProfile,capable,encounter_scaling::configured,now);
        };
        linkScaling();
        if(admitted) {
            // A zero count between waves is not a board departure.
            const bool between=nj::network.LocalScene()==nj::Scene::Hub||actors::departing;
            session->CloudReadiness(!nj::practiceProfile&&between&&!enemies::book.HasLivingEnemies(),&spores::Choose);
            const auto posted=hooks.posted.count.load();
            if(role==Role::Host&&posted!=seenStart) {
                std::lock_guard lock(postedMutex);
                const auto index=hooks.posted.index.load();
                const auto tick=hooks.posted.tick.load();
                const auto selected=reader->digest==postedBoard.digest&&index<reader->bossMaps.size()?reader->bossMaps[index]:0;
                std::uint64_t word{};
                if(scaling.BossStart(selected,session->SupportsBossStart(),tick,now,word)){
                    seenStart=posted;
                    session->BeginStart(index,hooks.posted.reroute.load(),postedBoard,tick,word);
                }
            }
            auto send=[&](std::span<const std::uint8_t> data){return udp.Send(peer,data);};
            auto rules=[&](const HostRules& r){
                // A signed retransmission belongs to the same in-flight board import.
                if(!received||*received!=r){received=std::make_shared<HostRules>(r);receivedId=RulesId(r);}
            };
            hooks.latch.SignedSession(nj::shared.signedStartRequired.load());
            const auto seq=session->CurrentSeq();
            Progress progress{seq,seq!=0&&nj::network.LocalScene()==nj::Scene::Encounter,encounter_spawn::Sync(*session,true,now)};
            enemies::Link(*session,now,run.live);guest_combat::Link(now);
            auto scoreRoom=[&]{
                const auto link=enemies::channel.Raw();
                const auto previous=scoreboard::ledger.View().room;
                const bool differentPair=link.hostBoot&&link.joinBoot&&(previous.host!=link.hostBoot||previous.guest!=link.joinBoot);
                if(previous&&(differentPair||(session->CurrentSeq()&&previous.start!=session->CurrentSeq())))
                    scoreboard::ledger.Forget();
                if(!nj::practiceProfile&&session->Total()&&link.Fresh(now)&&nj::network.LocalScene()==nj::Scene::Encounter){
                    std::uint64_t look{};
                    {std::lock_guard lock(nj::shared.mutex);look=nj::shared.local.look;}
                    scoreboard::ledger.Begin(scoreboard::From(link),link.host?scoreboard::Seat::Host:scoreboard::Seat::Guest,
                        session->Record(session->Total()-1).index,look,encounter_outcome::journal.ScoreToken(link.run));
                }
                const auto kept=scoreboard::ledger.View().room;
                const bool bound=kept&&kept.host==(role==Role::Host?session->Boot():session->PeerBoot())&&
                    kept.guest==(role==Role::Host?session->PeerBoot():session->Boot())&&kept.start==session->CurrentSeq();
                return bound||scoreLease.Allows(kept,now)?kept:scoreboard::Room{};
            };
            auto scoring=scoreRoom();
            auto extra=[&](std::span<const std::uint8_t> wire,const sockaddr_in& from,std::uint64_t readAt){
                if(scoreboard::Marker(wire)){
                    scoreboard::Packet packet;
                    if(scoring&&scoreboard::Decode(*signer,wire,packet)&&scoring==packet.room)scoreboard::ledger.Receive(packet);
                    return true;
                }
                if(shared_pause::channel.Receive(*signer,wire,now))return true;
                if(world_resources::Receive(*signer,wire))return true;
                if(world_resources::loot::Receive(*signer,wire))return true;
                if(boss_schedule::channel.Receive(*signer,wire,now,readAt,enemies::scopeVersion.load()))return true;
                if(arcade::arrivals.Receive(*signer,wire,now,readAt,enemies::scopeVersion.load()))return true;
                return theater::arrivals.Receive(*signer,wire,now)||scaling.Receive(*signer,wire,now)||guest_combat::channel.Receive(wire,now)||host_wounds::channel.Receive(wire,now)||enemies::Receive(wire,from,peer,now);
            };
            Pump(udp,*signer,peer,*session,role==Role::Join?&hooks.latch:nullptr,counters,now,run.live,cache.Now(),fresh,send,progress,offer.get(),rules,&enemies::book,nullptr,extra);
            boss_schedule::channel.ProcessedThrough(udp.ProcessedThrough());
            arcade::arrivals.ProcessedThrough(udp.ProcessedThrough());
            enemies::Link(*session,now,run.live);guest_combat::Link(now);
            linkScaling();scaling.SendDue(*signer,now,send);
            const auto link=enemies::channel.Raw();
            const auto settings=scaling.Current(now);
            const auto expiry=scaling.Expiry(now);
            // Arm the guest even before Following() becomes true. The script
            // can enter synchronously while issuing that signed start.
            if(boundStart!=session->CurrentSeq()){
                boundStart=session->CurrentSeq();boundAttempt=attempt;
            }
            const boss_setup::Key boardKey{link.hostBoot,link.joinBoot,boundStart,boundAttempt,bossMap};
            boss_setup::entry.Publish(boardKey,session->BossSettings(),now);
            const bool bossSession=session->Following()&&!nj::practiceProfile&&!leavingBoss&&run.live;
            boss_setup::departure.Publish({{link.hostBoot,link.joinBoot,bossSession?session->CurrentSeq():0u,attempt,bossMap},
                                            expiry,settings.boss,settings.assault,false});
            const auto choice=boss_setup::entry.Current(boardKey);
            if(bossSession&&bossMap==boss_rooms::Theater&&choice.sub==bossMap&&attempt==boundAttempt&&
               link.Fresh(now)&&theater::installed&&session->SupportsTheaterDecision()){
                // A pending entry or a suspended journal is not an end event.
                // Only a current, matching live lease may authorize repeats.
                using Window=encounter_outcome::Journal::BirthWindow;
                const auto token=encounter_outcome::journal.Active();
                const auto window=encounter_outcome::journal.Births(link.run,bossMap,attempt);
                const bool open=window==Window::Open&&choice.agreed&&choice.count==settings.assault&&choice.health==settings.boss;
                const auto scope=enemies::scopeVersion.load();
                std::array<theater::Proof,3> members{};
                if(window==Window::Open&&theater::arrivals.Requested())
                    for(unsigned i=0;i<members.size();++i)
                        members[i]=enemies::TheaterProof(link,scope,theater::Sources[i],now);
                const auto freshUntil=(std::min)(expiry,link.at+nr_enemy::LinkFreshMs);
                theater::arrivals.Link({link.hostBoot,link.joinBoot,link.run,link.encounter},scope,
                    link.host,choice.count,open?freshUntil:0,window==Window::Closed,attempt,token,members);
                theater::arrivals.SendDue(*signer,now,send);
            }else theater::arrivals.Link({},0,false,1,0,true);
            if(bossSession&&boss_rooms::Uses(bossMap,boss_rooms::Arrivals::Original)&&arcade::installed&&attempt){
                // Keep the attempt identifiable during a gap. A zero lease
                // allows local list selection but no traffic or pairing.
                const bool current=link.Fresh(now)&&expiry;
                const bool open=current&&!actors::departing&&encounter_outcome::journal.OpenForBirths(link.run,bossMap,attempt);
                arcade::arrivals.Link({link.hostBoot,link.joinBoot,link.run,link.encounter},enemies::scopeVersion.load(),
                    attempt,link.host,open?expiry:0,current&&!open&&encounter_outcome::journal.ScoreToken(link.run)!=0);
                if(open)arcade::arrivals.SendDue(*signer,now,send);
            }else arcade::arrivals.Link();
            if(bossSession&&boss_infected::ScriptRoom(bossMap)&&attempt){
                const bool current=link.Fresh(now)&&expiry&&encounter_scaling::CanApplyRules();
                const bool open=current&&!actors::departing&&encounter_outcome::journal.OpenForBirths(link.run,bossMap,attempt);
                boss_schedule::channel.Link({enemies::scopeVersion.load(),link.hostBoot,link.joinBoot,bossMap,link.run,
                    link.encounter,link.host,boss_rooms::Boss,attempt},open?expiry:0,
                    current&&!open&&encounter_outcome::journal.ScoreToken(link.run)!=0);
                if(open)boss_schedule::channel.SendDue(*signer,now,send);
            }else boss_schedule::channel.Link();
            scoring=scoreRoom();
            if(scoring&&peer.Ready()&&scoreboard::ledger.View().capable&&session->PeerPresent(now)){
                scoreLease.Renew(scoring,now);scoreSigner=signer;scorePeer=peer;
            }
            if(auto packet=scoreboard::ledger.Send(scoring,now))send(scoreboard::Encode(*signer,*packet));
            shared_pause::channel.SendDue(*signer,now,pauseTogether,send);
            world_resources::SendDue(*signer,now,lastResourceSend,send);
            world_resources::loot::SendDue(*signer,now,lastLootSend,send);
            enemies::Send(now,send);guest_combat::channel.Flush(now,send);host_wounds::channel.Flush(now,send);
            if(role==Role::Join)activeRules.store(session->RulesCurrent()?received:nullptr);
            actors::encounterStart=session->CurrentSeq();
            encounter_spawn::Sync(*session,true,now);
        } else {
            encounter_spawn::Sync(*session,false,now);
            boss_schedule::channel.Link();
            boss_setup::entry.Publish({},0,now);
            boss_setup::departure.Publish({});arcade::arrivals.Link();theater::arrivals.Link({},0,false,1,0,true);
            std::array<std::uint8_t,2048> discard{};sockaddr_in sender{};
            for(unsigned n=0;n<32;++n){
                const auto count=udp.Receive(sender,discard);if(count<0)break;
                if(!scoreSigner||!scorePeer.Same(sender))continue;
                scoreboard::Packet packet;
                const auto bytes=std::span(discard).first(static_cast<size_t>(count));
                if(scoreboard::Decode(*scoreSigner,bytes,packet)&&scoreLease.Allows(packet.room,now)&&packet.kind!=scoreboard::Kind::Offer)
                    scoreboard::ledger.Receive(packet);
            }
            if(scoreSigner&&scoreboard::ledger.View().ending){
                if(auto packet=scoreboard::ledger.Send(scoreLease.room,now))udp.Send(scorePeer,scoreboard::Encode(*scoreSigner,*packet));
            }
        }
        encounter_scaling::hunted.Update(huntedRoom,leaveRoom,role==Role::Host,scaling.Current(now),
            scaling.Expiry(now),now,scaling.AdmissionReason());
        encounter_scaling::effective.Set(scaling.Current(now),scaling.Expiry(now),scaling.HoldoutGoalAgreed(now));
        const auto current=role==Role::Host?offer:activeRules.load();
        const bool present=signer&&session->PeerPresent(now)&&!session->SameRole();
        const bool tracePresent=readPairing&&view.paired&&present;
        tw_player_native::TraceSession(tracePresent,role==Role::Host,role==Role::Host?session->Boot():session->PeerBoot(),
                                      role==Role::Host?session->PeerBoot():session->Boot());
        if(tracePresent)schedule.Paired();
        // Timestamp the genuine peer message and identify the local encounter independently of startup capacity.
        const bool inEncounter=session->CurrentSeq()!=0&&nj::shared.actorAllowed.load(std::memory_order_acquire)&&
            nj::network.LocalScene()==nj::Scene::Encounter;
        const bool localHost=role==Role::Host;
        scaling.Record(encounter_scaling::history,{localHost?session->Boot():session->PeerBoot(),
            localHost?session->PeerBoot():session->Boot(),inEncounter?session->CurrentSeq():0u,bossMap?attempt:0,bossMap},localHost,now);
        const auto captureScope=inEncounter&&readPairing&&view.paired&&signer?
            (static_cast<std::uint64_t>(epoch)<<32)|session->CurrentSeq():0;
        const auto hostEncounter=localHost?captureScope:0;
        if(readPairing||!inEncounter||!localHost){
            const auto guestEncounter=guestFreeze.Update(captureScope,!localHost&&partner_velocity::enabled,[&]{
                const auto link=enemies::channel.Raw();
                if(link.host||!link.connected||!link.enabled||link.hostBoot!=session->PeerBoot()||
                   link.joinBoot!=session->Boot())return 0u;
                return assault_director::director.Ordinal(enemies::WaveScope(link));
            });
            freeze::Encounter(localHost?hostEncounter:guestEncounter,now);
            host_hang::journal.SetEncounter(hostEncounter,now);
        }
        r21_combat_coordinator::admission.Observe(role==Role::Host,readPairing&&view.paired&&present,
            role==Role::Host?session->Boot():session->PeerBoot(),role==Role::Host?session->PeerBoot():session->Boot(),
            session->PeerSeen(),now,inEncounter?session->CurrentSeq():0u);
        join_flow::pairing.Friend(present,now);
        const auto currentId=role==Role::Host?offerId:receivedId;
        nj::network.After(now,run.live,current!=nullptr,current?static_cast<int>(current->mode):-1,current?currentId:0,
            cache.Now().known,cache.Now().digest,present,cache.Now().known&&reader->digest==cache.Now().digest?reader->canonical:std::string_view{});
        const bool leaving=traceWasPresent&&!tracePresent;
        const bool dueReport=now-lastReport>=1000||reportedStart!=startRevision.load()||leaving;
        if(leaving)recorder->flushMovement.store(true);
        const bool publish=writerStarted&&schedule.Due(dueReport,leaving);
        std::uint64_t captureUs{};
        entry_wait::Service(entryBarrier,now,epoch,*session,bool(signer),[&]{
            if(publish){
                const auto begin=status_writer::Micros();
                reports.Next().join=nj::network.CaptureStatusLocked();
                captureUs=status_writer::Micros()-begin;
            }
        });
        if(dueReport) {
            reportedStart=startRevision.load();
            lastReport=now;
            if(publish){
                requestReport(now,run.live,present,captureUs);
                schedule.Published(leaving);
            }
        }
        traceWasPresent=tracePresent;
        const bool enemyActive=admitted&&peer.Ready()&&enemy_animation::nativeCommands&&enemies::worldActive.load(std::memory_order_relaxed);
        udp.Ingress(ingress);
        wireEvidence.Finish();
        // Use r97's per-frame publish/FD_READ wait. Keep board and encounter work on the normal pass.
        const HANDLE published=enemyActive?r97_roots::FrameEvent():nullptr,readable=enemyActive||directSocket?udp.ReadEvent():nullptr;
        const HANDLE playerFrame=tw_state::Published(),playerSocket=nj::network.MovementReadEvent();
        static const HANDLE timer=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS);
        static bool armed=false;
        const auto began=enemy_animation::Micros();
        for(;;){
            const auto elapsed=(enemy_animation::Micros()-began)/1000;
            if(elapsed>=15)break;
            HANDLE events[4]{};DWORD size{};
            if(playerFrame)events[size++]=playerFrame;
            if(playerSocket)events[size++]=playerSocket;
            if(readable)events[size++]=readable;
            if(published)events[size++]=armed&&timer?timer:published;
            const auto left=static_cast<DWORD>(15-elapsed);
            if(!size){Sleep(left);break;}
            const auto wake=WaitForMultipleObjects(size,events,FALSE,left);
            if(wake>=WAIT_OBJECT_0+size)break;
            const auto signal=events[wake-WAIT_OBJECT_0];const auto at=GetTickCount64();
            limb_record::NetworkBatch readyEvidence(at);
            if(signal==playerFrame||signal==playerSocket){
                nj::network.Before(at);
                // Control can pair while this wait still has the old ingress gate.
                // Rebuild it before draining the guest's first run datagram.
                if(directSocket&&!admitted)break;
            }else if(signal==readable){
                if(directSocket&&!admitted){
                    udp.DrainFast([](auto,const sockaddr_in&){return true;});
                    nj::network.Before(at);break;
                }
                join_flow::PairingView latest;
                if(!join_flow::ReadPairing(&NoReturnJoinPairing,latest)||!latest.paired||latest.epoch!=epoch){
                    udp.Ingress(nullptr);break;
                }
                bool writable{};
                udp.DrainPaired(peer,[&](auto bytes,const sockaddr_in& from){
                    return enemies::Receive(bytes,from,peer,at);
                },&writable,&enemies::book);
                if(directSocket)nj::network.Before(at);
                if(writable&&enemies::CommandsPending())
                    enemies::Send(at,[&](auto bytes){return udp.Send(peer,bytes);});
            }else{
                if(signal==published&&timer){
                    LARGE_INTEGER due{};due.QuadPart=-20000; // original r97 batches one frame for 2 ms
                    if(SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE)){armed=true;continue;}
                }
                armed=false;enemies::Send(at,[&](auto bytes){return udp.Send(peer,bytes);});
            }
        }
    }
    nj::network.LeaveOnShutdown();
    if(status_quit::waitGateway)workers.gateway.request_stop();
    workers.lobby.request_stop();

    finishStatus();
}
