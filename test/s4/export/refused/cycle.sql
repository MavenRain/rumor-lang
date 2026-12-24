UPDATE names SET module='left' WHERE module='base' AND name='keep';
DELETE FROM history WHERE id IN (SELECT id FROM names WHERE module='base' AND name='_v0');
DELETE FROM names WHERE module='base' AND name='_v0';
UPDATE names SET module='user',name='mark' WHERE module='right';
