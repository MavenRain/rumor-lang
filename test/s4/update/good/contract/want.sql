-- A contract gets a new proof of the same type. The affected contract has the
-- same type too.
INSERT INTO item(key,word,type,value,a) VALUES
 ('side','law','Path Bool true true','refl',''),('k1','contract','Path Bool true true','refl',''),
 ('k2','contract','Path Bool true true','{a}','side'),
 ('kept1','contract','Path Bool true true','{a}','k1'),('kept2','contract','Path Bool true true','{a}','k2');
INSERT INTO file VALUES(1,'side','side'),(2,'k','k2');
INSERT INTO step VALUES('base','side','side'),('base','k','k1'),('caller','kept','kept1');
INSERT INTO said VALUES('changed',0,'base','k','k1','k2'),('affected',1,'caller','kept','kept1','kept2');
