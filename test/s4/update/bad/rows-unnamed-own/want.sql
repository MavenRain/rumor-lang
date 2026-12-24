-- The definition between g and top has no name, and its own row to g is absent.
INSERT INTO item(key,word,type,value,a,b) VALUES
 ('b1','def','Bool','true','',''),('b2','def','Bool','false','',''),
 ('g1','def','Bool','{a}','b1',''),
 ('mid1','def','Type','Path Bool {a} {b}','g1','b1'),
 ('top1','def','Type','{a}','mid1','');
INSERT INTO file VALUES(1,'b','b2');
INSERT INTO step VALUES('base','b','b1'),('caller','g','g1'),('caller','mid','mid1'),
 ('deep','top','top1');
INSERT INTO verdict VALUES('STORE_INVALID','','','');
