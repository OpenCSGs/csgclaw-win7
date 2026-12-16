package main

import (
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"path/filepath"
)

type previousVersion struct {
	Build     string `json:"build"`
	Installed string `json:"installed"`
	Bytes     int64  `json:"bytes"`
	Keep      bool   `json:"keep"`
}

func measure(root string, m manifest) (int64, error) {
	var size int64
	for name := range m.Files {
		p, err := regularPath(root, name)
		if err != nil {
			return 0, err
		}
		info, err := os.Lstat(p)
		if os.IsNotExist(err) {
			continue
		}
		if err != nil {
			return 0, err
		}
		size += info.Size()
	}
	return size, nil
}

// Only a completed transaction can become a retained version. Before that the
// journal and its backup are exclusively owned by rollback.
func previous(target string) (*previousVersion, error) {
	work := workspace(target)
	if _, err := os.Lstat(work); os.IsNotExist(err) {
		return nil, nil
	}
	if err := validateWork(target); err != nil {
		return nil, err
	}
	var done bool
	if err := readJSON(filepath.Join(work, "complete.json"), &done); os.IsNotExist(err) {
		return nil, nil
	} else if err != nil {
		return nil, err
	}
	if !done {
		return nil, nil
	}
	var saved previousVersion
	if err := readJSON(filepath.Join(work, "previous.json"), &saved); os.IsNotExist(err) {
		return nil, nil
	} else if err != nil {
		return nil, err
	}
	current, err := owned(target)
	if err != nil {
		return nil, err
	}
	if current.Build == "" || saved.Installed != current.Build {
		return nil, errors.New("backup does not match installed build")
	}
	return &saved, nil
}

func managePrevious(target, action string) error {
	saved, err := previous(target)
	if err != nil {
		return err
	}
	if action == "previous" {
		return json.NewEncoder(os.Stdout).Encode(saved)
	}
	if saved == nil || (action == "ready" && saved.Keep) {
		return nil
	}
	// Never leave a half-deleted journal at the active recovery path.
	work := workspace(target)
	trash, err := os.MkdirTemp(filepath.Dir(work), ".csgclaw-cleanup-")
	if err != nil {
		return err
	}
	if err := os.Rename(work, filepath.Join(trash, "completed")); err != nil {
		_ = os.Remove(trash)
		return err
	}
	return os.RemoveAll(trash)
}

func recordPrevious(target, policy string) error {
	work := workspace(target)
	backup := filepath.Join(work, "backup")
	if _, err := os.Lstat(filepath.Join(backup, "CSGClaw.exe")); os.IsNotExist(err) {
		return nil
	}
	old, err := owned(backup)
	if err != nil {
		return err
	}
	current, err := owned(target)
	if err != nil {
		return err
	}
	if current.Build == old.Build {
		return nil
	}
	size, err := measure(backup, old)
	if err != nil {
		return err
	}
	return writeJSON(filepath.Join(work, "previous.json"), previousVersion{Build: old.Build, Installed: current.Build, Bytes: size, Keep: policy == "keep"})
}

func estimate(target string) error {
	m, err := owned(target)
	if err != nil {
		return err
	}
	size, err := measure(target, m)
	if err != nil {
		return err
	}
	fmt.Printf("%.1f MiB", float64(size)/(1024*1024))
	return nil
}
