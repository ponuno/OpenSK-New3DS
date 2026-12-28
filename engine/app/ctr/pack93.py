"""Runtime payloads shared by the SD installer and the desktop converter."""
CORE = "records actor_records ui_records quest_ai env roomenv doors physics navmesh navroute"
PACKS = ("sky stars skyfx anims anims_turn ragdoll fpcam horses werewolf killmoves tails "
         "player_anims player_moves player_skin arrows bows combatsnd actors actors_npc "
         "actors_static wardrobe emittance snow effpal particles magicfx")

def payloads(root):
    return {
        "core": {n+".osk":root/"core"/(n+".osk") for n in CORE.split()},
        "effects": {n+".osk":root/"packs"/(n+".osk") for n in PACKS.split()},
        "maps": {"maps58.bin":root/"maps93.bin","maps58.idx":root/"maps93.idx",
                 "oct94.bin":root/"oct94.bin"},
        "title": {"title93.bin":root/"title93.bin"},
    }
