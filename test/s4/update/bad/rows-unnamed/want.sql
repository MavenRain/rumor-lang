-- The definition between b and top has no name, and the row from top to it is
-- absent. No name reaches it, so only the text of top shows that it is used.
INSERT INTO item(key,word,type,value,a,b) VALUES
 ('b1','def','Bool','true','',''),('b2','def','Bool','false','',''),
 ('mid1','def','Bool','{a}','b1',''),
 ('top1','def','Type','Path Bool {a} {b}','mid1','b1');
INSERT INTO file VALUES(1,'b','b2');
INSERT INTO step VALUES('base','b','b1'),('caller','mid','mid1'),('deep','top','top1');
INSERT INTO verdict VALUES('STORE_INVALID','','','');
