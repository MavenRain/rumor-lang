-- The body changes. The callers on two levels stay good, and caller.free,
-- which is not affected, keeps its row.
INSERT INTO item(key,word,type,value,a) VALUES
 ('b1','def','Bool','true',''),('b2','def','Bool','false',''),('kept','def','Fin 3','2',''),
 ('f1','def','Bool -> Bool','fun (_v0 : Bool) => {a}','b1'),
 ('f2','def','Bool -> Bool','fun (_v0 : Bool) => {a}','b2'),
 ('free','def','Fin 3','{a}','kept'),
 ('t1','law','Path Bool ({a} true) ({a} false)','refl','f1'),
 ('t2','law','Path Bool ({a} true) ({a} false)','refl','f2');
INSERT INTO file VALUES(1,'b','b2'),(2,'kept','kept');
INSERT INTO step VALUES('base','b','b1'),('base','kept','kept'),('caller','f','f1'),('caller','free','free'),('deep','t','t1');
INSERT INTO said VALUES('changed',0,'base','b','b1','b2'),('affected',1,'caller','f','f1','f2'),('affected',2,'deep','t','t1','t2');
