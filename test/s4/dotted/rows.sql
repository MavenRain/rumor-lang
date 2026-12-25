SELECT o.module||'.'||o.name,u.module||'.'||u.name FROM dependencies x JOIN names o ON o.hash=x.owner JOIN names u ON u.hash=x.dep ORDER BY 1,2;
SELECT count(*) FROM definitions WHERE hash<>lower(hex(sha3('rumor-v1'||char(10)||text,256)));
