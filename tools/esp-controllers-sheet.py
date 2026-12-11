W,H=1180,1000
o=[]
def t(x,y,s,size=14,w=400,fill="#222",anchor="start"):
    o.append(f'<text x="{x}" y="{y}" font-size="{size}" font-weight="{w}" fill="{fill}" text-anchor="{anchor}" font-family="DejaVu Sans,Arial">{s}</text>')
def r(x,y,w,h,fill,stroke="#888",rx=8,sw=1):
    o.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}"/>')
def l(x1,y1,x2,y2,c,w=5):
    o.append(f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="{c}" stroke-width="{w}" stroke-linecap="round"/>')
def p(d,c,w=5):
    o.append(f'<path d="{d}" fill="none" stroke="{c}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"/>')
def res(x,y,label,vert=False):
    if vert: r(x-9,y,18,36,"#FAC775","#854F0B",4); t(x+16,y+23,label,13,700,"#633806")
    else: r(x,y-9,40,18,"#FAC775","#854F0B",4); t(x+20,y-15,label,13,700,"#633806","middle")
GREEN="#2E9E3E"; BLUE="#1F3A93"; BLACK="#222"; GND_C="#555"
o.append(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}">')
r(0,0,W,H,"#fff","#fff",0)
t(30,40,"eksi6 · ESP32 → 6 controllers (forward + reverse) · Wi-Fi test",24,700)
t(30,64,"Only the RIGHT screw strip is used. The LEFT strip stays free for the HOTRC receiver later. Find screws by their big printed label.",14,400,"#444")
# legend
lx=30
for c,n in [(GREEN,"green = forward / speed"),(BLUE,"dark blue = reverse"),(BLACK,"black = ground")]:
    l(lx,88,lx+40,88,c,6); t(lx+48,93,n,14,700,c); lx+=260
# ---------------- PANEL A: board
r(20,110,640,560,"#F6FBF4","#9CC59A",12)
t(36,136,"A · On the green board",18,700,"#27500A")
r(40,160,70,480,"#E5E5E5","#AAA",8); t(75,185,"LEFT",12,700,"#777","middle"); t(75,201,"strip",12,400,"#777","middle")
for i in range(9): o.append(f'<circle cx="75" cy="{230+i*44}" r="11" fill="#CCC" stroke="#999"/>')
t(75,632,"free",12,700,"#777","middle")
r(120,160,110,480,"#1C1C1C","#444",8); t(175,400,"ESP32",16,700,"#DDD","middle"); t(175,180,"USB ↑",12,400,"#AAA","middle")
t(175,420,"USB power bank",11,400,"#AAA","middle")
labels=["5V","GND","SD3","SD2","P13","GND #2","P12","P14","P27","P26","P25","P33"]
r(240,160,110,480,"#CFE8C8","#6A9F62",8)
ys={}
for i,lab in enumerate(labels):
    y=190+i*38; ys[i]=y
    u=i in (1,4,5,6,7)
    o.append(f'<circle cx="330" cy="{y}" r="12" fill="{"#E6E6E6" if u else "#B8B8B8"}" stroke="#555" stroke-width="{2.5 if u else 1}"/>')
    o.append(f'<line x1="323" y1="{y-6}" x2="337" y2="{y+6}" stroke="#666" stroke-width="2"/>')
    t(314,y+5,lab,14 if u else 12,700 if u else 400,"#111" if u else "#888","end")
t(240,656,"P27 · P26 · P25 · P33 = receiver: leave as is today",12,400,"#777")
def bs(x,y,name):
    r(x,y-28,96,56,"#2C2C2A","#888",6); t(x+48,y-6,name,13,700,"#EEE","middle"); t(x+48,y+12,"100k G–S",11,400,"#BBB","middle")
    t(x+8,y+5,"G",12,700,"#85B7EB"); t(x+86,y+5,"D",12,700,"#EEE")
    l(x+48,y+28,x+48,y+46,BLACK,4); l(x+36,y+46,x+60,y+46,BLACK,3); l(x+40,y+51,x+56,y+51,BLACK,3); l(x+44,y+56,x+52,y+56,BLACK,3)
    t(x+64,y+56,"S → GND",11,700,"#333")
y1,y4,y5,y6,y7=ys[1],ys[4],ys[5],ys[6],ys[7]
l(342,y1,640,y1,BLACK,6); r(440,y1-34,200,24,"#222","#222",6); t(540,y1-17,"BLACK: all 6 + both S",12,700,"#fff","middle")
p(f"M342 {y4} L400 {y4} L400 300 L430 300","#378ADD",3)
o.append(f'<rect x="393" y="310" width="14" height="26" rx="3" fill="#FAC775" stroke="#854F0B"/>'); t(388,328,"100 Ω",11,700,"#633806","end")
bs(430,300,"BS107 R"); l(526,300,560,300,BLUE,6); r(560,289,90,22,BLUE,BLUE,6); t(605,305,"rev 4·5·6",12,700,"#fff","middle")
p(f"M342 {y5} L400 {y5} L400 470 L430 470","#378ADD",3)
o.append(f'<rect x="393" y="405" width="14" height="26" rx="3" fill="#FAC775" stroke="#854F0B"/>'); t(390,400,"100 Ω",11,700,"#633806","end")
bs(430,470,"BS107 L"); l(526,470,560,470,BLUE,6); r(560,459,90,22,BLUE,BLUE,6); t(605,475,"rev 1·2·3",12,700,"#fff","middle")
p(f"M342 {y6} L380 {y6} L380 570 L420 570",GREEN,5); o.append('<rect x="420" y="562" width="30" height="16" rx="3" fill="#FAC775" stroke="#854F0B"/>'); t(435,556,"1 kΩ",11,700,"#633806","middle")
l(450,570,470,570,GREEN,5); r(470,558,180,24,GREEN,GREEN,6); t(560,575,"GREEN 4·5·6",12,700,"#fff","middle")
p(f"M342 {y7} L365 {y7} L365 612 L420 612",GREEN,5); o.append('<rect x="420" y="604" width="30" height="16" rx="3" fill="#FAC775" stroke="#854F0B"/>'); t(435,598,"1 kΩ",11,700,"#633806","middle")
l(450,612,470,612,GREEN,5); r(470,600,180,24,GREEN,GREEN,6); t(560,617,"GREEN 1·2·3",12,700,"#fff","middle")
# ---------------- PANEL B: one controller
r(680,110,480,560,"#F7F5FD","#AFA9EC",12)
t(696,136,"B · At every controller (same for all 6)",18,700,"#3C3489")
r(720,170,180,300,"#D8D8D8","#888",10); t(810,200,"Controller",16,700,"#222","middle"); t(810,222,"(1 … 6)",13,400,"#444","middle")
# throttle plug
r(900,240,30,70,"#333","#333",4); t(810,265,"throttle plug",12,400,"#333","middle")
l(930,252,1040,252,"#C62828",4); t(1048,257,"red: NOT used",12,700,"#C62828")
l(930,275,1040,275,GREEN,6); t(1048,280,"green",13,700,GREEN)
l(930,298,1040,298,BLACK,6); t(1048,303,"black",13,700,BLACK)
# reverse pad
r(780,360,60,40,"#2F7D32","#1B5E20",4); t(810,385,"F3/F4",12,700,"#fff","middle")
p("M840 380 L1040 380",BLUE,6); t(1048,385,"dark blue",13,700,BLUE)
t(720,425,"Reverse pad inside the controller:",12,700,"#333")
t(720,443,"• normal type: F3   • MG CON board: F4",12,400,"#333")
t(720,461,"(see the photos from 7 and 11 Dec)",12,400,"#666")
# joining
r(700,500,440,150,"#fff","#AFA9EC",8)
t(716,526,"Join per side, then one wire to the board:",14,700,"#3C3489")
t(716,552,"Left  = controllers 1 · 2 · 3",13,700,"#222"); t(716,572,"Right = controllers 4 · 5 · 6",13,700,"#222")
t(716,600,"• 3 greens → one wire → 1 kΩ → P14 (left) / P12 (right)",12,400,"#222")
t(716,620,"• 3 dark blues → D of BS107 L (left) / BS107 R (right)",12,400,"#222")
t(716,640,"• all 6 blacks → GND screw (top of right strip)",12,400,"#222")
# ---------------- PANEL C: test
r(20,690,1140,290,"#FFF8EC","#EF9F27",12)
t(36,718,"C · Test over Wi-Fi (wheels in the air!)",18,700,"#854F0B")
steps=["1  Battery off. Wire as above. ESP32 on the USB power bank.",
"2  Phone/laptop on Honsel_Crew → open http://eksi6.local (or the IP).",
"3  Firmware → Check for update → Install the newest build. Page reloads by itself.",
"4  Battery on (controllers on). On the page: ‘Reverse wires are connected’ is ticked.",
"5  Speed 20 %. Hold ↑ : all 6 forward.   Hold ↓ : all 6 backwards.",
"6  Hold ↺ : left side back, right side forward.   Hold ↻ : the opposite.",
"7  Wrong side moves? tick ‘Swap sides’.  One side backwards on ↑ ? tick ‘Invert left/right’.",
"8  A single wheel does not reverse? check its dark blue wire (F3 vs F4)."]
for i,s in enumerate(steps): t(40,750+i*27,s,14,400 if i%1 else 400,"#333")
o.append('</svg>')
open("/tmp/sheet/esp-controllers-wiring.svg","w").write("\n".join(o))
