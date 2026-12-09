"""Offline identity and API checks for the exact supported retail executable."""
import argparse
import hashlib
import json
import re
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EXPECTED = "5bab2dccf313b1b89f41957aab679a618be8a135e65cff9bfd40ce0069ec8d31"
BINDINGS = {
    "controllerVelocity": 0x1d379f0, "enemyDamageDispatch": 0x395360,
    "singleBulletDispatchCall": 0x11a0aee,
    "npcTakeDamage": 0x64ca50, "objectLocator": 0xd45510,
    "worldClockMultiplier": 0x423f00, "gameClockNow": 0xd3afb0,
    "playerHealth": 0xc91b40, "playerTakeDamage": 0xca8910,
    "buddyPathUpdateCall": 0xb0ed33, "buddyPathUpdate": 0xb107a0,
    "playerPathUpdateCall": 0xb0ed3b, "playerPathUpdate": 0xb123f0,
    "cameraHudQueryCall": 0x824db2, "cameraHudQuery": 0xf7a730,
    "conditionalHudCleanupCall": 0xf7b71e, "hudCleanup": 0x1f21570,
    "promptReceiverCall": 0x87e2a9, "promptReceiver": 0x1f21500,
    "promptDispatch": 0x87e2b6, "promptSkip": 0x87e2e9,
    "actorLookupCompare": 0xe52000, "actorLookupNext": 0xe52006,
    "widgetFirstChildCall": 0x1e544e4, "widgetFirstChild": 0x1340b10,
    "attachmentCall": 0xDBB2BB, "attachments": 0x1CEB380,
    "modelJoint": 0x1353E10, "worldJoint": 0x1353B80,
    "frameCall": 0x2BB67B, "frameCallee": 0x1D065E0,
    "nameCall": 0xDB0093, "initNameCall": 0xDB19F9, "seatNames": 0xDB19C5, "nameCallee": 0x1342320,
    "firstHub": 0x104CE50, "storeHub": 0x104BE10, "scriptStoreHub": 0x1050595,
    "setRoot": 0x1DC93C0, "retireHandle": 0x1341480, "widgetFind": 0x1E51810,
    "taskSelect": 0x1B73B10, "findDefinition": 0x1C31DF0,
    "setRunInfo": 0x104C440, "setDifficulty": 0x424240, "currentSymbol": 0xD64710,
    "broadcast": 0x1650830, "scriptInHub": 0x104FC60, "scriptPaused": 0xD542F0,
    "spawnRegistration": 0xDC22E9, "spawnOptions": 0xDC248B,
    "slotFromSpawn": 0xDC2306, "nameArgs": 0xDB007D,
    "readFocus": 0x1B3E830, "takeFocus": 0x1FFA270,
    "cameraAssist": 0x824940, "assistCall": 0x81F2B8, "pickCamera": 0xC5D7C0,
    "addListener": 0x1A52C90, "removeListener": 0x1A53630, "addListenerCall": 0x1E5F028,
    "removeListenerTail":0x1E5F1E1, "listenerOwnerStore":0x1E5F00C,
}
def image(path, functions=None, metadata=None):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != EXPECTED:
        raise ValueError("unsupported retail executable")
    pe = struct.unpack_from("<I", data, 60)[0]
    if metadata is not None:
        metadata["imageBase"], = struct.unpack_from("<Q", data, pe+24+24)
    count, = struct.unpack_from("<H", data, pe+6)
    size, = struct.unpack_from("<H", data, pe+20)
    sections = [struct.unpack_from("<IIII", data, pe+24+size+40*i+8) for i in range(count)]
    def read(address, length):
        for virtual, start, raw_size, raw in sections:
            if start <= address and address+length <= start+min(virtual,raw_size):
                return data[raw+address-start:raw+address-start+length]
        raise ValueError(hex(address))
    if functions is not None:
        directory, length = struct.unpack_from("<II",data,pe+24+112+3*8)
        for start, end, _ in struct.iter_unpack("<III",read(directory,length)):
            functions[start]=end
    return read

def fnv(data):
    result = 0xcbf29ce484222325
    for b in data:
        result = ((result^b)*1099511628211)&0xffffffffffffffff
    return result

def check(file, emit=False):
    functions = {}
    metadata = {}
    read = image(file,functions,metadata)
    # r97's infected NPC class calls this selector to decide stealth off-guard eligibility.
    off_guard, infected_table, selector_slot = 0x4d27c0, 0x2b9e658, 0x1740
    assert struct.unpack("<Q",read(infected_table+selector_slot,8))[0] == metadata["imageBase"]+off_guard
    assert fnv(read(off_guard,40)) == 0x9aba3586a46c8a06
    def target(at):
        raw = read(at,5)
        assert raw[0] == 0xe8
        return at+5+struct.unpack_from("<i",raw,1)[0]
    # Both independently owned post-path caches are serviced from the same player update.
    assert target(BINDINGS["singleBulletDispatchCall"]) == BINDINGS["enemyDamageDispatch"]
    # A finishing melee move can debit the victim's health without generating
    # a normal player damage event. Check its dispatch and both participants.
    finish_entries = {
        "healthDamage": (0x1feb9a0, 0x92, 0x3c2, 0x76af021a9fb78e24),
        "healthPredict": (0x1feb7d0, 0x1cb, 0x1cb, 0xa1ff1e6034a2f6f9),
        "healthSet": (0x1fecf70, 0x84, 0x84, 0x7ee5e383e411e79b),
        "finishCaller": (0x1d4fbb0, 0x41, 0x41, 0x6e5f7965137648f2),
        "actionName": (0xe7c350, 0xa0, 40, 0xecec5d9eb0d8d3c8),
        "attacker": (0xe7c4a0, 0xae, 40, 0x2fde138fb14035a1),
        "defender": (0xe7c550, 0xae, 40, 0xffa66980b8ebda3c),
        "throwableSpawn": (0x11b6ed0, 0x914, 32, 0x2b0c8bd3d0f21007),
    }
    for entry, unwind_length, verified_length, expected in finish_entries.values():
        assert functions[entry] == entry + unwind_length
        assert fnv(read(entry, verified_length)) == expected
    for slot, method in ((0x18,"healthDamage"), (0x20,"healthPredict"), (0x58,"healthSet")):
        assert struct.unpack("<Q", read(0x2fc1050 + slot, 8))[0] == 0x140000000 + finish_entries[method][0]
    assert read(0x1d4fbd5, 6) == bytes.fromhex("488b11ff5218")
    assert target(BINDINGS["buddyPathUpdateCall"]) == BINDINGS["buddyPathUpdate"]
    assert target(BINDINGS["playerPathUpdateCall"]) == BINDINGS["playerPathUpdate"]
    assert read(0xb0ed38,3) == read(0xb0ed40,3) == bytes.fromhex("488bcf")
    assert target(0xb0ed43) == 0xb11a10  # following forward-path update
    assert target(0xb108c2) == target(0xb12506) == 0x4b5bc0
    assert target(0xb1091e) == target(0xb1254e) == 0x4a6080
    assert read(0xb10923,7) == bytes.fromhex("498986401f0000")
    assert read(0xb12553,7) == bytes.fromhex("498986201f0000")
    # R5: both updates identify their actor by its own handle fields (+0x80 entry,
    # +0x94 generation), which survive a memory move. The constructor zeroes both
    # caches and teardown clears them, so a skipped partner may hold no pointer.
    assert read(0xb10871,7) == read(0xb124c9,7) == bytes.fromhex("498b8e80000000")
    assert read(0xb10880,7) == read(0xb124d4,7) == bytes.fromhex("418b8e94000000")
    assert read(0xb096ff,7) == bytes.fromhex("4889b3201f0000") and read(0xb09719,7) == bytes.fromhex("4889b3401f0000")
    assert read(0xb0efba,11) == bytes.fromhex("48c787401f000000000000")
    assert read(0xb0f0ba,11) == bytes.fromhex("48c787201f000000000000")
    # R6: a player-class fall death broadcasts the global player-died event (no sender),
    # which ends a No Return run. The removed hideout partner can no longer send it.
    assert read(0xb55a33,10) == bytes.fromhex("48ba")+struct.pack("<Q",fnv(b"player-died"))
    assert 0xb559fb+struct.unpack("<i",read(0xb559f7,4))[0]==0x2ca7ac0 and read(0x2ca7ac0,11)==b"Fall Death\0"
    assert 0xb55a0a+struct.unpack("<i",read(0xb55a06,4))[0]==0x2ca7848 and read(0x2ca7848,12)==b"player-died\0"
    assert target(0xb55a69)==0x1b8b1d0
    assert target(0x4b5c38) == 0x1257f10 and read(0x1257fc4,1) == b"\xcc"
    assert read(0x2dd4dd8,21) == b"dataIn == pHeapBlock\0"
    # The separate retail teardown routines still release and clear their own caches.
    assert target(0xb0efb5) == target(0xb0f0b5) == 0x4b5bc0
    assert target(BINDINGS["frameCall"]) == BINDINGS["frameCallee"]
    assert target(BINDINGS["attachmentCall"]) == BINDINGS["attachments"]
    assert target(BINDINGS["promptReceiverCall"]) == BINDINGS["promptReceiver"]
    assert target(0x824daa)==BINDINGS["promptReceiver"] and read(0x824daf,3)==bytes.fromhex("488bc8")
    assert target(BINDINGS["cameraHudQueryCall"])==BINDINGS["cameraHudQuery"]
    assert target(0xf7a76d)==0x1e53550 and target(0x1e53580)==0x1e544e0
    # The infected encounter encounters an empty actor handle in an otherwise live list.
    assert functions[0xe51f90]==0xe52043 and target(0xe4095e)==0xe51f90
    for branch in (0xe51fd7,0xe51fe3,0xe51fec,0xe51ff4):
        op,delta=struct.unpack('<Bb',read(branch,2))
        assert op in (0x74,0x75) and branch+2+delta==BINDINGS['actorLookupCompare']
    assert read(0xe52000,9)==bytes.fromhex('48395948742041ffc0')
    assert read(0xe52009,9)==bytes.fromhex('453b82c049000072ae')
    # The disconnected guest asks for a widget while its HUD root is absent. Both
    # the child enumerator and the widget consumer already support an empty result.
    assert target(0xf7d9a3)==BINDINGS['promptReceiver'] and target(0xf7d9d5)==0x1e53550
    assert target(BINDINGS['widgetFirstChildCall'])==BINDINGS['widgetFirstChild']
    assert read(0x1e544e9,5)==bytes.fromhex('4885c07427') and read(0x1e53588,5)==bytes.fromhex('4885c07456')
    assert target(0xf7d9dd)==0xf5f800 and read(0xf5f800,7)==bytes.fromhex('33c04885c97425')
    assert target(0x1e544e4)==0x1340b10 and read(0x1340b10,7)==bytes.fromhex("488b8180000000")
    assert target(0xf7b6e9)==0xdac080 and target(0xdac089)==0xdabea0
    assert target(BINDINGS["conditionalHudCleanupCall"])==BINDINGS["hudCleanup"]
    assert read(0xf7b71c,2)==bytes.fromhex("7405") and target(0x1f21587)==BINDINGS["retireHandle"]
    hud_handle=0x1f21507+struct.unpack("<i",read(0x1f21503,4))[0]
    assert hud_handle==0x955a728==0x1f215a5+struct.unpack("<i",read(0x1f215a1,4))[0]
    # The separate whole-UI reload must retain its own native cleanup and recreation.
    assert target(0x1b41807)==BINDINGS["hudCleanup"] and target(0x1b41840)==0x1f21d20
    assert read(0x87e2b6,13)==bytes.fromhex("488bc84c8b0041ff90c8030000")
    assert read(0x87e2e9,8)==bytes.fromhex("4c8bac24a0020000")
    assert target(BINDINGS["nameCall"]) == BINDINGS["nameCallee"]
    assert target(BINDINGS["initNameCall"]) == BINDINGS["nameCallee"]
    assert target(BINDINGS["assistCall"])==BINDINGS["cameraAssist"]
    assert target(BINDINGS["addListenerCall"])==BINDINGS["addListener"]
    assert read(0x1e5f1e1,1)==b"\xe9" and 0x1e5f1e6+struct.unpack("<i",read(0x1e5f1e2,4))[0]==BINDINGS["removeListener"]
    listener=0x1e5f025+struct.unpack("<i",read(0x1e5f021,4))[0]
    assert listener==0x1e5f1da+struct.unpack("<i",read(0x1e5f1d6,4))[0]
    assert listener+24==0x1e5f014+struct.unpack("<i",read(0x1e5f010,4))[0]
    assert read(0xdb19c7,8)==struct.pack("<Q",fnv(b"player"))
    assert read(0xdb19d7,10)==bytes.fromhex("33c04889842408040000")
    assert target(BINDINGS["scriptStoreHub"]) == BINDINGS["storeHub"]
    assert target(0xdc24dd) == target(0xdc4f90) == 0xdc1d20
    assert read(0xdc22e9,7)[:3]==bytes.fromhex("488d15")
    assert 0xdc22f0+struct.unpack_from("<i",read(0xdc22ec,4))[0]==0x41227b0
    assert read(0xdb007f,8)==struct.pack("<Q",fnv(b"player"))
    r97_contracts = {
        "controllerVelocity": (0xd, 0xe752ce1d5036305f),
        "enemyDamageDispatch": (0x1f3, 0xdcabfb3806bd3e96),
        "npcTakeDamage": (96, 0xf696a998df5e9416),
        "objectLocator": (0x189, 0xa2321c300357ff3c),
        "worldClockMultiplier": (0x13b, 0x40277ab60535b0fb),
        "gameClockNow": (0xa5, 0xbde95a0ca5e66cc5),
        "playerHealth": (0x9b, 0x4072cd31db0293fe),
        "playerTakeDamage": (0x16f, 0xfaa52aaf6d97c331),
    }
    for name, (length, expected) in r97_contracts.items():
        if fnv(read(BINDINGS[name], length)) != expected:
            raise ValueError(f"r97 retail contract differs: {name}")
    # Legacy r97 fingerprints for these three began 16 bytes past the callable entry.
    # Verify both identities and require the actual call to start an unwind range.
    old_body = {"gameClockNow":0x302d3bed87dd346f,
                "playerHealth":0xbac4cddb5608ce2f,"playerTakeDamage":0x44f0222aa581453f}
    for name, expected in old_body.items():
        entry=BINDINGS[name]
        length=r97_contracts[name][0]
        if functions.get(entry)!=entry+length or entry+16 in functions or fnv(read(entry+16,length-16))!=expected:
            raise ValueError(f"retail function boundary or legacy body differs: {name}")
    if functions.get(BINDINGS["worldClockMultiplier"])!=BINDINGS["worldClockMultiplier"]+r97_contracts["worldClockMultiplier"][0]:
        raise ValueError("retail clock setter entry differs")
    # The attachment solver returns the same 32-byte slot whose contents the mod records.
    assert functions[BINDINGS['worldJoint']]==0x1353bea
    assert fnv(read(BINDINGS['worldJoint'],0x6a))==0x9b10fc72963786fb
    assert read(0x1353bd1,14)==bytes.fromhex('48c1e30548039fa8000000488bc3')
    equipment=(ROOT/'src/equipment_native.hpp').read_text(encoding='utf-8')
    equipment_functions={}
    for name,entry,length,digest in re.findall(r'Target (\w+)\{"[^"]+",(0x[0-9a-f]+),(0x[0-9a-f]+),(0x[0-9a-f]+)ULL\}',equipment):
        start,size=int(entry,16),int(length,16)
        assert functions.get(start)==start+size and fnv(read(start,size))==int(digest,16)
        equipment_functions[name]=entry
    assert set(equipment_functions)=={'Give','Has','RequestDraw','RequestHolster','CanEquip','ContextPlayer'}
    hashes={name:fnv(read(addr,32)) for name,addr in BINDINGS.items()}
    header = ["#pragma once", "#include <array>", "#include <cstdint>", "namespace standalone::retail {",
              'inline constexpr char gameHash[]="'+EXPECTED+'";',
              "struct Pin {std::uintptr_t at; std::uint64_t hash;};"]
    header += [f"inline constexpr std::uintptr_t {n}=0x{a:x};" for n,a in BINDINGS.items()]
    header += [f"inline constexpr std::uintptr_t listenerNode=0x{listener:x};"]
    header += ["inline constexpr Pin pins[]={"]+[f"    {{{n},0x{v:016x}ULL}}," for n,v in hashes.items()]+["};",
              "inline bool Matches(std::uintptr_t base, Pin p) {",
              "    std::array<unsigned char,32> bytes{};",
              "    if(!native_join::native::ReadBytes(base+p.at,bytes.data(),bytes.size()))return false;",
              "    std::uint64_t h=14695981039346656037ULL; for(auto b:bytes)h=(h^b)*1099511628211ULL;",
              "    return h==p.hash;", "}", "}"]
    content="\n".join(header)+"\n"
    path=ROOT/"src/retail_pins.hpp"
    if emit: path.write_text(content,encoding="utf-8")
    if path.read_text(encoding="utf-8")!=content: raise ValueError("standalone bindings differ")
    count=0
    stock=(ROOT/"src/lib/join-run/pins.hpp").read_text()
    for at,length,h in re.findall(r"Module::Game,(0x[0-9a-f]+),(\d+),(0x[0-9a-f]+)ULL",stock):
        assert fnv(read(int(at,16),int(length)))==int(h,16)
        count+=1
    for at,length,h in re.findall(r"Range \w+\{(0x[0-9a-f]+),(0x[0-9a-f]+),(0x[0-9a-f]+)ULL", (ROOT/"src/lib/run-join/run-settings/pins.hpp").read_text()):
        assert fnv(read(int(at,16),int(length,16)))==int(h,16)
        count+=1
    # Compare the real pending-to-active copy instructions, including the two
    # axes whose physical order differs from the network order.
    pending=(0x4824,0x4828,0x482c,0x4834,0x4830)
    active=(0x4810,0x4814,0x4818,0x4820,0x481c)
    copied=read(0x12144d9,0x53)
    assert copied.startswith(bytes.fromhex("8b8fc8400000")) and bytes.fromhex("898fc4400000") in copied
    for src,dest in zip(pending,active):
        assert bytes.fromhex("8b8f")+struct.pack("<I",src)+bytes.fromhex("898f")+struct.pack("<I",dest) in copied
    assert target(0xfe1e7d)==0x1270a80 and target(0xfe1ea7)==0x1a4d8c0
    assert read(0xfe1e82,8)==bytes.fromhex("33ff89b8c4400000")
    assert read(0x2b55ef8,19)==b"difficulty-changed\0"
    # Find copies the refreshed participant state, then resolves the two roles it supplies to the stock move rater.
    assert target(0xe52718) == 0xe36eb0
    assert read(0xe36fa1,9) == bytes.fromhex("c4c178108640010000")
    assert read(0xe36fb4,8) == bytes.fromhex("c5f8118540010000")
    assert target(0xe445dd) == target(0xe445fa) == 0xe51920
    assert read(0xe445e7,7) == bytes.fromhex("488987f8010000")
    assert read(0xe44604,7) == bytes.fromhex("48898700020000")
    assert target(0xe36f9c) == 0x133da80
    assert read(0xec6c40,14) == bytes.fromhex("488b8950010000488b0148ff6068")
    assert read(0xe618b9,1) == bytes([0xe9]) and 0xe618be + struct.unpack("<i",read(0xe618ba,4))[0] == 0xe5edd0
    # The original per-player update queues its own handle, and its independent finish pass
    # resolves the generation before it calls the companion method and clears the queue.
    assert target(0xec82a7) == target(0xec8342) == 0x1270a80 and target(0xec82d9) == 0xda9050
    assert read(0xec82bb,3) == read(0xec8356,3) == bytes.fromhex("41ffd0")
    assert read(0xec82e1,5) == bytes.fromhex("4885c07456")
    assert read(0xec82f0,6) == bytes.fromhex("ff9268010000") and read(0xec8300,6) == bytes.fromhex("ff9278010000")
    assert read(0xec8306,13) == bytes.fromhex("488b8b800000008b8394000000")
    assert read(0xec83ef,9) == bytes.fromhex("413988940000007535")
    assert read(0xec8420,6) == bytes.fromhex("ff9080010000") and read(0xec7d03,4) == bytes.fromhex("41ff5008")
    def rip_target(displacement, following):
        return following + struct.unpack("<i",read(displacement,4))[0]
    assert rip_target(0xec82d3,0xec82d7) == rip_target(0xec83c0,0xec83c4) == 0x4133eb0
    assert rip_target(0xec8333,0xec8337) == rip_target(0xec83a9,0xec83ad) == rip_target(0xec843b,0xec8443) == 0x413406c
    assert target(0x2b9f79) == 0xec83a0
    assert rip_target(0x16e7c3,0x16e7c7) == 0x4133eb0
    assert read(0x16e7c7,25) == bytes.fromhex("b90200000033d26690488910895008488d40104883e90175f0")
    assert rip_target(0xec82a3,0xec82a7) == 0x413406c
    # The remote actor can request a screen camera through the active and reset branches
    # of this single melee helper. Check its callers independently of the plugin hooks.
    assert functions[0xeb8120] == 0xeb8315 and functions[0x1b25190] == 0x1b25306
    assert target(0xeb9e78) == 0xeb8120
    assert target(0xeb828b) == target(0xeb82e1) == 0x1b25190
    assert target(0xedd34a) == 0xedd010 and functions[0xedd010] == 0xedd1c4
    # Normal player/controller motion path, independently checked against the pinned image.
    velocity_methods = ((0xdade90,133,0x64c173d76e8e074d),(0x1d36370,794,0x0d1408d1e536e2e5),
                        (0x1d379f0,13,0xe752ce1d5036305f),(0x1d37a00,104,0x8e71a9867cec9455),
                        (0x1b0a000,1224,0xd6577ca421145fd9),(0x1643230,587,0xbf16c4c93ce64145))
    for offset,size,checksum in velocity_methods:
        assert fnv(read(offset,size))==checksum
    assert struct.unpack("<Q",read(0x2cfc988+0x6a8,8))[0]==0x140000000+0xdade90
    assert target(0x1b0a471)==0x1643230 and target(0x1d37a10)==0x156f490
    assert read(0x2affde4,4)==struct.pack('<f',.0001)
    controller_writers=(0x1d36370+0x16,0x1d379f0+4,0x1d37a00+0x3e,0x1d37a00+0x55)
    for store in controller_writers:
        assert struct.pack("<I",0x5a0) in read(store,12)
    result={"partnerVelocityStoreRvas":[hex(x) for x in controller_writers],"partnerVelocityGetterAndProbe":True,"ownerMeleeCameraCallTargetsVerified":True,"stockProbeQueueSlots":2,"stockPartnerProbeCycleVerified":True,"stockDefenderRowVerified":True,"retailDifficultyCommitVerified":True,"gameSha256":EXPECTED,"inheritedBindings":count,"standaloneBindings":len(hashes),
            "stockSlotRegistration":True,"retailCallTargetsVerified":True,"pairedCrashHudChainVerified":True,
            "infectedOffGuardSelectorVerified":True,
            "pairedCrashNavigationChainVerified":True,"infectedActorAndDisconnectedHudVerified":True,"r97Contracts":sorted(r97_contracts),
            "equipmentFunctionStarts":equipment_functions,"worldJointResultSlotVerified":True,
            "combatEntries":{key:hex(value[0]) for key,value in finish_entries.items()},
            "finisherReturnsFromHealthDamage":True,
            "verifiedFunctionStarts":{k:hex(BINDINGS[k]) for k in (*old_body,"worldClockMultiplier")},"gameProcessAccessed":False}
    return result

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("game",type=Path)
    p.add_argument("--emit",action="store_true")
    p.add_argument("--receipt",type=Path)
    args=p.parse_args()
    result=check(args.game,args.emit)
    if args.receipt: args.receipt.write_text(json.dumps(result,indent=2)+"\n")
    print(json.dumps(result))
