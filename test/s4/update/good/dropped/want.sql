-- The new file does not have gone. The name stays and the item moves. near is
-- in the file, so it is changed and not affected.
INSERT INTO item(key,word,type,value,a) VALUES
 ('b1','def','Bool','true',''),('b2','def','Bool','false',''),
 ('near1','def','Bool','{a}','b1'),('near2','def','Bool','{a}','b2'),
 ('gone1','def','Bool -> Bool','fun (_v0 : Bool) => {a}','b1'),
 ('gone2','def','Bool -> Bool','fun (_v0 : Bool) => {a}','b2');
INSERT INTO file VALUES(1,'b','b2'),(2,'near','near2');
INSERT INTO step VALUES('base','b','b1'),('base','near','near1'),('base','gone','gone1');
INSERT INTO said VALUES('changed',0,'base','b','b1','b2'),('changed',0,'base','near','near1','near2'),('affected',1,'base','gone','gone1','gone2');
