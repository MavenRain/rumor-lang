-- The refused definition has no name, so the answer has its old hash.
INSERT INTO item(key,word,type,value,a,b) VALUES
 ('b1','def','Bool','true','',''),('b2','def','Bool','false','',''),
 ('mid1','law','Path Bool {a} true','refl','b1',''),('top1','law','Path Bool {a} true','{b}','b1','mid1');
INSERT INTO file VALUES(1,'b','b2');
INSERT INTO step VALUES('base','b','b1'),('caller','mid','mid1'),('deep','top','top1');
INSERT INTO verdict SELECT 'UPDATE_REFUSED','1:1','#'||hash,'PATH_BOUNDARY' FROM made WHERE key='mid1';
