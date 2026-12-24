-- The old base.y uses the old base.x, but no name of another file has it. The
-- update makes no new version of it, so the store gets no row for one.
INSERT INTO item(key,word,type,value,a) VALUES
 ('x1','def','Fin 3','0',''),('x2','def','Fin 3','1',''),('y1','def','Fin 3','{a}','x1'),('y2','def','Fin 3','2',''),
 ('top1','def','Fin 3','{a}','y1'),('top2','def','Fin 3','{a}','y2');
INSERT INTO file VALUES(1,'x','x2'),(3,'y','y2');
INSERT INTO step VALUES('base','x','x1'),('base','y','y1'),('caller','top','top1');
INSERT INTO said VALUES('changed',0,'base','x','x1','x2'),('changed',0,'base','y','y1','y2'),
 ('affected',1,'caller','top','top1','top2');
