-- The name b had the value 0 and now has the value 1. The import in caller has
-- the hash of the value 0. The update to 2 does not move c, and in n only the
-- current hash changes.
INSERT INTO item(key,word,type,value,a,b) VALUES
 ('b0','def','Fin 3','0','',''),('b1','def','Fin 3','1','',''),('b2','def','Fin 3','2','',''),
 ('c0','def','Fin 3','{a}','b0',''),
 ('n1','def','Type','Path (Fin 3) {a} {b}','b0','b1'),('n2','def','Type','Path (Fin 3) {a} {b}','b0','b2');
INSERT INTO file VALUES(1,'b','b2');
INSERT INTO step VALUES('base','b','b0'),('brother','e','b1'),('caller','c','c0'),('caller','n','n1'),
 ('base','b','b1');
INSERT INTO said VALUES('changed',0,'base','b','b1','b2'),('affected',1,'caller','n','n1','n2');
