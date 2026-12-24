-- The type hash of b stays the same, but the law of its caller becomes false.
INSERT INTO item(key,word,type,value,a) VALUES
 ('b1','def','Bool','true',''),('b2','def','Bool','false',''),('l1','law','Path Bool {a} true','refl','b1');
INSERT INTO file VALUES(1,'b','b2');
INSERT INTO step VALUES('base','b','b1'),('caller','l','l1');
INSERT INTO verdict VALUES('UPDATE_REFUSED','1:1','caller.l','PATH_BOUNDARY');
