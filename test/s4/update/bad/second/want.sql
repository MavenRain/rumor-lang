-- The first affected definition passes its check, and the second does not.
INSERT INTO item(key,word,type,value,a) VALUES
 ('b1','def','Bool','true',''),('b2','def','Bool','false',''),
 ('mid1','def','Bool','{a}','b1'),('top1','law','Path Bool {a} true','refl','mid1');
INSERT INTO file VALUES(1,'b','b2');
INSERT INTO step VALUES('base','b','b1'),('caller','mid','mid1'),('deep','top','top1');
INSERT INTO verdict VALUES('UPDATE_REFUSED','1:1','deep.top','PATH_BOUNDARY');
