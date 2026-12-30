"""Recover script-level service declarations and verify the Warehouse server defaults."""
import argparse
import json
import re
import struct
from pathlib import Path
from scripts import DEFAULT_PACKAGE, iter_texts
from level import Package


def extract():
    package = Package(DEFAULT_PACKAGE)
    contract = {}
    owners = ['SA2Server', 'SA2ServerDev', 'SA2ServerImp', 'SA2RoomSystem', 'SA2PlayerController']
    sources = {owner: (idx, text) for idx, owner, text in iter_texts(package, owners)}
    declarations = {}
    for i, line in enumerate(sources['SA2Server'][1].splitlines(), 1):
        match = re.match(r'^\s*(native function|event)\s+((?:CQ|CN|SA|SN)_\w+)\s*\(([^)]*)\)', line)
        if match:
            kind, name, args = match.groups()
            declarations[name] = dict(kind=kind, line=i, parameters=args.strip())
    contract['SA2Server'] = dict(export=sources['SA2Server'][0], declarations=declarations)
    dev = sources['SA2ServerDev'][1]
    prefix, rest = dev.split('if( _auto_dest == "InGameWare" )', 1)
    preset = rest.split('else if', 1)[0]
    options = {key: int(val) for key, val in re.findall(r'opt\.us_(\w+)\s*=\s*(\d+)\s*;',
                                                      prefix.rsplit('opt.us_name', 1)[1]+preset)}
    contract['InGameWare'] = dict(options=options, export=sources['SA2ServerDev'][0],
                                  line=prefix.count('\n')+1)
    for i, e in package.exports.items():
        if e.name in ('Default__SA2Game', 'Default__SA2PlayerController', 'Default__SA2Pawn'):
            props, _ = package.properties(i)
            step = props.get('MaxStepHeight')
            if isinstance(step, bytes) and len(step)==8 and not any(step[:4]):
                props['MaxStepHeight'] = struct.unpack('<4xf', step)[0]
            keys = ('SpawnProtectionTime','DefaultMinRespawnDelay','DefaultQuickRespawnDelay',
                    'DefaultMeshScale','MaxStepHeight','GroundSpeed','JumpZ','BaseEyeHeight')
            contract[e.name] = dict(export=i, properties={k: props[k] for k in keys if k in props})
    return contract


def verify(data):
    d = data['SA2Server']['declarations']
    for message in ('CQ_CreateRoom SA_CreateRoom CQ_JoinRoom SA_JoinRoom SN_JoinRoomPlayer '
                    'CQ_ChangePlayerState SN_ChangePlayerOption CQ_StartBattle SN_StartBattle '
                    'CQ_ReadyBattleSuccess SA_ReadyBattleSuccess SN_EndBattleBegin SN_EndBattle '
                    'CQ_EndBattle SA_EndBattle CQ_LeaveRoom SA_LeaveRoom SN_LeaveRoomPlayer '
                    'CQ_ChangeTeam CQ_ChangeCaptain CQ_SwapTeam').split():
        assert message in d, message
    opt=data['InGameWare']['options']
    assert [opt[k] for k in ['mapID','targetPlayerNum','targetKillCount','targetTime','targetRound']]==[1,16,100,600,1]
    assert data['Default__SA2Game']['properties']['SpawnProtectionTime']==4
    assert data['Default__SA2PlayerController']['properties']['DefaultMinRespawnDelay']==10
    print(len(d), 'single-line service declarations, Warehouse defaults verified')


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--out',type=Path,default=Path('work/contract.json'))
    args=ap.parse_args()
    result=extract()
    verify(result)
    args.out.write_text(json.dumps(result,indent=2)+'\n')
