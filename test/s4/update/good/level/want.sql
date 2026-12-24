-- The level of z is 2, because y is between x and z, and y also changes. The
-- old hash of z is lower than that of w, so only the levels put w first.
INSERT INTO item(key,word,type,value,a) VALUES
 ('x1','def','Fin 2','0',''),('x2','def','Fin 2','1',''),
 ('y1','def','Fin 2','{a}','x1'),('y2','def','Fin 2','{a}','x2'),
 ('z1','def','Fin 2','{a}','y1'),('z2','def','Fin 2','{a}','y2'),
 ('w1','law','Path (Fin 2) {a} {a}','refl','x1'),('w2','law','Path (Fin 2) {a} {a}','refl','x2');
INSERT INTO file VALUES(1,'x','x2'),(2,'y','y2');
INSERT INTO step VALUES('base','x','x1'),('base','y','y1'),('caller','z','z1'),('caller','w','w1');
INSERT INTO said VALUES('changed',0,'base','x','x1','x2'),('changed',0,'base','y','y1','y2'),
 ('affected',1,'caller','w','w1','w2'),('affected',2,'caller','z','z1','z2');
INSERT INTO counter VALUES(1,4,NULL),(2,2,0);
