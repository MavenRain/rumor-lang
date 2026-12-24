-- caller.same has the old hash of base.y. It moves to the new base.x, but its
-- caller gets the new base.y, because the item of the new file is first.
INSERT INTO item(key,word,type,value,a) VALUES
 ('x1','def','Fin 3','0',''),('x2','def','Fin 3','1',''),('y1','def','Fin 3','{a}','x1'),('y2','def','Fin 3','2',''),
 ('same2','def','Fin 3','{a}','x2'),('top1','def','Fin 3','{a}','y1'),('top2','def','Fin 3','{a}','y2');
INSERT INTO file VALUES(1,'x','x2'),(3,'y','y2');
INSERT INTO step VALUES('base','x','x1'),('base','y','y1'),('caller','same','y1'),('caller','top','top1');
INSERT INTO said VALUES('changed',0,'base','x','x1','x2'),('changed',0,'base','y','y1','y2'),
 ('affected',1,'caller','same','y1','same2'),('affected',2,'caller','top','top1','top2');
