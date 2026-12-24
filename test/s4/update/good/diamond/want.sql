-- Two paths and a direct use go to one caller, which is on level 2 and is
-- calculated one time. The names left and again have one definition.
INSERT INTO item(key,word,type,value,a,b,c) VALUES
 ('b1','def','Bool','true','','',''),('b2','def','Bool','false','','',''),
 ('left1','def','Bool','{a}','b1','',''),('left2','def','Bool','{a}','b2','',''),
 ('right1','def','Bool -> Bool','fun (_v0 : Bool) => {a}','b1','',''),
 ('right2','def','Bool -> Bool','fun (_v0 : Bool) => {a}','b2','',''),
 ('top1','law','Path Bool ({a} {b}) {c}','refl','right1','left1','b1'),
 ('top2','law','Path Bool ({a} {b}) {c}','refl','right2','left2','b2');
INSERT INTO file VALUES(1,'b','b2');
INSERT INTO step VALUES('base','b','b1'),('caller','left','left1'),('caller','again','left1'),('caller','right','right1'),('deep','top','top1');
INSERT INTO said VALUES('changed',0,'base','b','b1','b2'),
 ('affected',1,'caller','left','left1','left2'),('affected',1,'caller','again','left1','left2'),
 ('affected',1,'caller','right','right1','right2'),('affected',2,'deep','top','top1','top2');
-- Three callers use b, but its hash is loaded one time: one reused item.
INSERT INTO counter VALUES(1,4,1),(2,1,0);
