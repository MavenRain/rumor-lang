-- No name reaches the law, so the update does not make it again. It would be
-- false.
INSERT INTO item(key,word,type,value,a) VALUES
 ('b1','def','Bool','true',''),('b2','def','Bool','false',''),('l1','law','Path Bool {a} true','refl','b1');
INSERT INTO file VALUES(1,'b','b2');
INSERT INTO step VALUES('base','b','b1');
INSERT INTO loose VALUES(0,'l1');
INSERT INTO empty VALUES('caller');
INSERT INTO said VALUES('changed',0,'base','b','b1','b2');
