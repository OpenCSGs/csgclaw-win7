package main

import (
	"crypto/sha256"
	"csgclaw/internal/im"
	"encoding/json"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"slices"
	"strings"
	"sync"
	"time"
)

const n = 10000

var path string

func ck(e error) {
	if e != nil {
		panic(e)
	}
}
func check(ok bool, what string) {
	if !ok {
		panic(what)
	}
}
func digest(rows []im.Message) string {
	h := sha256.New()
	for _, m := range rows {
		ck(json.NewEncoder(h).Encode([]any{m.ID, m.SenderID, m.Content, m.ClientMessageID, m.CreatedAt.UTC(), m.Metadata, m.RelatesTo, m.Attachments, m.Kind}))
	}
	return fmt.Sprintf("%x", h.Sum(nil))
}
func open() *im.Service                          { s, err := im.NewServiceFromPath(path); ck(err); return s }
func read(s *im.Service, id string) []im.Message { v, e := s.ListMessages(id); ck(e); return v }
func seed() {
	_, e := os.Stat(path)
	check(os.IsNotExist(e), "fixture exists")
	b := im.Bootstrap{CurrentUserID: im.AdminUserID}
	for _, id := range []string{"long", "legacy", "work", "other"} {
		r := im.Room{ID: id, Title: "历史会话 " + id, Members: []string{im.AdminUserID, im.ManagerUserID}}
		count := 5
		if id == "long" {
			count = n
		}
		for i := 0; i < count; i++ {
			text := fmt.Sprintf("旧用户 %04d 你好🌍 %s", i, strings.Repeat("z", 440))
			if i == 3 {
				text += strings.Repeat("长文本", 10500)
			}
			r.Messages = append(r.Messages, im.Message{ID: fmt.Sprint("msg-", i), SenderID: im.AdminUserID, CreatedAt: time.Unix(1700000000+int64(i), 0).UTC(), Content: text, Kind: im.MessageKindMessage, ClientMessageID: fmt.Sprint("client-", i), Metadata: map[string]any{"v": i, "nested": map[string]any{"key": "旧"}}})
		}
		b.Rooms = append(b.Rooms, r)
	}
	ck(im.SaveBootstrap(path, b))
	s := open()
	_, err := s.DeliverMessage(im.DeliverMessageRequest{RoomID: "legacy", SenderID: im.ManagerUserID, MessageID: "response", ThreadRootID: "msg-2", Content: "历史话题回复", Attachments: []im.MessageAttachmentUpload{{Name: "旧附件.txt", MediaType: "text/plain", Data: []byte("保留原始附件内容")}}})
	ck(err)
	s = open()
	h := digest(read(s, "long"))
	ck(os.WriteFile(filepath.Join(filepath.Dir(path), "expected.sha256"), []byte(h), 0600))
	fmt.Println("seed digest", h)
}
func verify(s *im.Service, extra ...string) {
	all := read(s, "long")
	check(len(all) == n+len(extra), fmt.Sprintf("length %d want %d", len(all), n+len(extra)))
	want, e := os.ReadFile(filepath.Join(filepath.Dir(path), "expected.sha256"))
	ck(e)
	got := digest(all[:n])
	check(string(want) == got, "history digest "+got)
	for i, text := range extra {
		check(all[n+i].Content == text, "out of order "+text)
	}
	v, e := s.GetThread("legacy", "msg-2")
	ck(e)
	check(v.Root.ID == "msg-2" && len(v.Replies) == 1 && v.Replies[0].Content == "历史话题回复" && len(v.Replies[0].Attachments) == 1 && len(v.Context) > 0, "thread")
	a := v.Replies[0].Attachments[0]
	f, e := s.AttachmentFile(a.ID)
	ck(e)
	data, e := os.ReadFile(f.Path)
	ck(e)
	check(string(data) == "保留原始附件内容" && a.Name == "旧附件.txt", "attachment")
	fmt.Println("verified", len(all), "history", got, "thread, context, attachment OK")
}
func send(s *im.Service, room, key string, create bool) string {
	m, c, e := s.CreateMessageOnce(im.CreateMessageRequest{RoomID: room, SenderID: im.AdminUserID, ClientMessageID: key, Content: key})
	ck(e)
	check(c == create && m.Content == key, "unexpected idempotence for "+key)
	return m.ID
}
func deliver(s *im.Service, text string) {
	_, e := s.DeliverMessage(im.DeliverMessageRequest{RoomID: "long", SenderID: im.ManagerUserID, MessageID: "progress", Content: text})
	ck(e)
}
func stress(s *im.Service) {
	var wg sync.WaitGroup
	for _, id := range []string{"work", "other"} {
		wg.Go(func() {
			for j := 0; j < 20; j++ {
				send(s, id, fmt.Sprintf("%s-%d", id, j), true)
			}
		})
	}
	results := make([]string, 13)
	creations := make([]bool, 13)
	for i := range results {
		wg.Go(func() {
			m, c, e := s.CreateMessageOnce(im.CreateMessageRequest{RoomID: "work", SenderID: im.AdminUserID, Content: "once", ClientMessageID: "one-key"})
			ck(e)
			results[i] = m.ID
			creations[i] = c
		})
	}
	wg.Wait()
	check(len(slices.Compact(results)) == 1, "multiple IDs")
	check(len(slices.DeleteFunc(creations, func(v bool) bool { return !v })) == 1, "duplicate creation")
	verifyStress(open())
}
func verifyStress(s *im.Service) {
	for _, id := range []string{"work", "other"} {
		ms := read(s, id)
		j, k := 0, 0
		for _, m := range ms[5:] {
			if m.Content == "once" {
				k++
				continue
			}
			check(m.Content == fmt.Sprintf("%s-%d", id, j), "order")
			j++
		}
		check(j == 20 && ((id == "work" && k == 1) || (id == "other" && k == 0)), "cross-room")
	}
	fmt.Println("parallel 2x20 with 13 same-key retries: exactly once, order OK")
}
func main() {
	mode := os.Args[1]
	dir := os.Args[2]
	path = filepath.Join(dir, "state.json")
	fmt.Println(runtime.GOOS, runtime.GOARCH, runtime.Version(), mode)
	if mode == "seed" {
		seed()
		verify(open())
		return
	}
	if mode == "kill" {
		bin, e := os.Executable()
		ck(e)
		cmd := exec.Command(bin, "child", dir)
		cmd.Stdout = os.Stdout
		cmd.Stderr = os.Stderr
		ck(cmd.Start())
		defer cmd.Process.Kill()
		until := time.Now().Add(3 * time.Minute)
		for {
			if _, e := os.Stat(filepath.Join(dir, "ready")); e == nil {
				break
			}
			check(time.Now().Before(until), "child timeout")
			time.Sleep(20 * time.Millisecond)
		}
		ck(cmd.Process.Kill())
		err := cmd.Wait()
		check(err != nil, "no forced exit")
		fmt.Println("forced exit after durable ack and during next pending operation", cmd.ProcessState.ExitCode())
		s := open()
		verify(s, "new", "final", "confirmed", "ack")
		send(s, "long", "ack", false)
		send(s, "long", "after", true)
		verify(open(), "new", "final", "confirmed", "ack", "after")
		return
	}
	s := open()
	switch mode {
	case "upgrade":
		verify(s)
		send(s, "long", "new", true)
		deliver(s, "draft")
		send(s, "long", "confirmed", true)
		deliver(s, "final")
		verify(open(), "new", "final", "confirmed")
		stress(s)
	case "child":
		send(s, "long", "ack", true)
		_, e := s.DeliverMessage(im.DeliverMessageRequest{RoomID: "long", SenderID: im.AdminUserID, Content: "uncommitted", Metadata: map[string]any{"gate": gate(dir)}})
		ck(e)
	case "rollback":
		verify(s, "new", "final", "confirmed", "ack", "after")
		verifyStress(s)
		send(s, "long", "rollback", true)
	case "again":
		verify(s, "new", "final", "confirmed", "ack", "after", "rollback")
		verifyStress(s)
	default:
		panic("mode")
	}
}

type gate string

func (g gate) MarshalJSON() ([]byte, error) {
	ck(os.WriteFile(filepath.Join(string(g), "ready"), []byte("ack"), 0600))
	time.Sleep(4 * time.Minute)
	return []byte("true"), nil
}
