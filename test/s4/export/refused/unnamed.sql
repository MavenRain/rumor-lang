DELETE FROM history WHERE id IN (SELECT id FROM names WHERE module='left');
DELETE FROM names WHERE module='left';
