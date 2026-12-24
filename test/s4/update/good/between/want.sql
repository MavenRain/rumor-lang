-- The definition between b and top has no name. It gets a new text, but no
-- name row and no place in the output.
INSERT INTO item(key,word,type,value,a) VALUES
 ('b1','def','Bool','true',''),('b2','def','Bool','false',''),
 ('mid1','def','Bool','{a}','b1'),('mid2','def','Bool','{a}','b2'),
 ('top1','def','Bool','{a}','mid1'),('top2','def','Bool','{a}','mid2');
INSERT INTO file VALUES(1,'b','b2');
INSERT INTO step VALUES('base','b','b1'),('deep','top','top1');
INSERT INTO loose VALUES(0,'mid1'),(1,'mid2');
INSERT INTO empty VALUES('caller');
INSERT INTO said VALUES('changed',0,'base','b','b1','b2'),('affected',2,'deep','top','top1','top2');
