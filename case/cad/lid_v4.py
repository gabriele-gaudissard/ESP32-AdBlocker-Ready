"""Full V4 lid for existing base: wider friction skirt and doubled latches."""
from pathlib import Path
import json,argparse
import cadquery as cq
import trimesh
try:
    from modello_originale import DEFAULTS,build,block,rounded_rect,capsule
except ImportError:
    from build_esp32_case import DEFAULTS,build,block,rounded_rect,capsule

OUT=Path('build/case')

def build_v4():
    p=DEFAULTS.copy(); parts=build(p)
    L,W,A=p['body_length'],p['body_width'],p['antenna_length']
    iy=W/2+p['side_clearance']; H=parts['dimensions']['base_height']; t=2.0
    # 0.15 mm wider per side than V3: total guide width 29.0 mm.
    gap=.10; sy=iy-gap
    lid=rounded_rect(-3,L+A+3,-iy-2,iy+2,0,t,3.0)
    rim=rounded_rect(-1+gap,L+A+1-gap,-sy,sy,t-.1,t+2.6,.7)
    inner=rounded_rect(-1+gap+1.2,L+A+1-gap-1.2,-sy+1.2,sy-1.2,t-.3,t+3.6,.35)
    rim=rim.cut(inner).cut(block(-4,5,-iy-3,iy+3,t-.2,t+3.6))
    lid=lid.union(rim)
    cd=H-(p['floor']+p['under_pcb_clearance']+p['pcb_thickness_assumed']+.3)
    # Relocate the forward hold-down outside the longer flexure span.
    for x in [5.5,L*.72]:
        for side in (-1,1):
            ya,yb=(W/2-.65,sy-.15) if side==1 else (-sy+.15,-W/2+.65)
            lid=lid.union(block(x-2.5,x+2.5,ya,yb,t-.1,t+cd))
    rx,fx=9.0,32.5
    bi,bo=12.0,14.4
    gi,go=2.1,.8
    ny=iy+1.6
    clips=[];noses=[];lands=[]
    for side in (-1,1):
        ya,yb=(9.75,16.3) if side==1 else (-16.3,-9.75)
        lid=lid.cut(block(rx-.15,fx+go,ya,yb,t,t+3.2))
        for cy,g in [(bi-gi/2,gi),(bo+go/2,go)]:
            lid=lid.cut(capsule((rx+fx+go)/2,side*cy,-.5,fx+go-rx,g,t+1,angle=0))
        lid=lid.cut(capsule(fx+go/2,side*((bi-gi+bo+go)/2),-.5,bo-bi+gi+go,go,t+1,angle=90))
        ya,yb=(bi,bo) if side==1 else (-bo,-bi)
        stem=block(28.8,33.2,ya,yb,t-.1,t+5.3)
        profile=[(side*bo,t+3.0),(side*ny,t+3.0),(side*ny,t+4.0),(side*bo,t+4.75)]
        nose=cq.Workplane('YZ',origin=(28.8,0,0)).polyline(profile).close().extrude(4.4)
        clip=stem.union(nose);lid=lid.union(clip)
        clips.append(clip);noses.append(nose)
    # Local rubbing lands add friction above the vent openings.
    for x,span in [(37.0,5.0),(61.5,3.5)]:
        for side in (-1,1):
            profile=[(side*(sy-.2),t+.35),(side*(sy+.25),t+1.25),(side*(sy-.2),t+2.25)]
            land=cq.Workplane('YZ',origin=(x-span/2,0,0)).polyline(profile).close().extrude(span)
            lid=lid.union(land);lands.append(land)
    # Shortened vent lengths preserve a >=1.4 mm printable web beside the flexures.
    for x in [6,18,23,28,33,48,53,58,62]:
        lid=lid.cut(capsule(x,0,-.5,17,2.4,t+1))
    lid=lid.cut(cq.Workplane('XY',origin=(-3.1,0,-.5)).circle(2.4).extrude(t+1))
    for x in [3.8,5.3,6.8,8.3]:
        lid=lid.cut(block(x-.35,x+.35,10.7,13.3,-.1,.4))
    assembled=lid.rotate((0,0,0),(1,0,0),180).translate((0,0,H+t))
    mb=parts['base']
    for side in (-1,1):
        ya,yb=(iy,iy+2) if side==1 else (-iy-2,-iy)
        mb=mb.union(block(27,35,ya,yb,H-2.8,H-2.6+.001))
    parts.update(lid=lid,lid_assembled=assembled,base_measured=mb,clips=clips,noses=noses,friction=lands)
    return parts

def export(parts,out=OUT):
    out.mkdir(parents=True,exist_ok=True)
    lid=parts['lid'];base=parts['base_measured'];H=parts['dimensions']['base_height']
    if not lid.val().isValid() or len(lid.solids().vals())!=1:raise RuntimeError('Invalid lid CAD')
    name='lid_v4.stl'
    cq.exporters.export(lid,str(out/name),tolerance=.025,angularTolerance=.08)
    m=trimesh.load_mesh(out/name)
    if not m.is_watertight or not m.is_winding_consistent or len(m.split())!=1:
        raise RuntimeError('Invalid print mesh')
    report={'revision':'V4_full_ToughPlus','base_reprint_required':False,
        'skirt_wider_per_side_vs_V3_mm':.15,'guide_gap_per_side_mm':.1,
        'friction_land_interference_mm':.15,'beam_thickness_mm':2.4,
        'latch_engagement_mm':1.6,'beam_length_mm':23.5,'latch_width_x_mm':4.4,
        'vertical_clearance_vs_measured_vent_mm':.2,
        'watertight':True,'winding_consistent':True,'connected_solids':1,
        'volume_mm3':round(m.volume,3),'mesh_dimensions_mm':m.extents.round(3).tolist(),
        'physical_retention_tested':False}
    assy=parts['lid_assembled']
    collisions={k:round(s.intersect(assy).val().Volume(),6) for k,s in [('PCB',parts['pcb']),('chip',parts['chip'])]}
    collisions['USB']=round(sum(u.intersect(assy).val().Volume() for u in parts['usb']),6)
    if max(collisions.values())>.001:raise RuntimeError(f'Component collision {collisions}')
    report['component_collisions_mm3']=collisions
    fvol=0
    for f in parts['friction']:
        fa=f.rotate((0,0,0),(1,0,0),180).translate((0,0,H+2))
        fvol+=fa.intersect(base).val().Volume()
    avol=base.intersect(assy).val().Volume()
    report['intentional_friction_overlap_mm3']=round(fvol,5)
    report['total_closed_overlap_mm3']=round(avol,5)
    if avol-fvol>.002:raise RuntimeError(f'Unintended base collision: {avol-fvol}')
    for nose in parts['noses']:
        n=nose.rotate((0,0,0),(1,0,0),180).translate((0,0,H+2))
        v=n.translate((0,0,.7)).intersect(base).val().Volume()
        if v<.05:raise RuntimeError('No positive capture')
        report.setdefault('capture_lift_0p7_mm3',[]).append(round(v,5))
    for i,clip in enumerate(parts['clips']):
        sign=(-1,1)[i]
        c=clip.rotate((0,0,0),(1,0,0),180).translate((0,0,H+2))
        if c.translate((0,sign*1.85,.7)).intersect(base).val().Volume()>.001:
            raise RuntimeError('Insufficient release clearance')
    # Export the actual nominal print base; base_measured is the tolerance-check proxy.
    cq.exporters.export(parts['base'],str(out/'base.stl'),tolerance=.035,angularTolerance=.1)
    cq.exporters.export(parts['feet'],str(out/'feet_4x.stl'),tolerance=.035,angularTolerance=.1)
    assembly=cq.Assembly(name='ESP32_S3_Case_V4')
    assembly.add(parts['base'],name='Base')
    assembly.add(assy,name='Lid_V4')
    for i,foot in enumerate(parts['assembled_feet']):assembly.add(foot,name=f'Foot_{i+1}')
    assembly.export(str(out/'case_v4.step'))
    cq.exporters.export(lid,str(out/'lid_v4.step'))
    check=cq.importers.importStep(str(out/'lid_v4.step'))
    if not check.val().isValid():raise RuntimeError('Invalid STEP roundtrip')
    report['step_valid']=True
    (out/'geometry_checks.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
    return report

if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('--out',type=Path,default=OUT)
    args=parser.parse_args();print(json.dumps(export(build_v4(),args.out),indent=2))
