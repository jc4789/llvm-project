;;; tsuki-include-fixer-test.el --- unit tests for tsuki-include-fixer.el  -*- lexical-binding: t; -*-

;;; Commentary:

;; Unit tests for tsuki-include-fixer.el.

;;; Code:

(require 'tsuki-include-fixer)

(require 'cc-mode)
(require 'ert)

(ert-deftest tsuki-include-fixer--insert-line ()
  "Unit test for `tsuki-include-fixer--insert-line'."
  (with-temp-buffer
    (insert "aa\nab\nac\nad\n")
    (let ((from (current-buffer)))
      (with-temp-buffer
        (insert "aa\nac\nad\n")
        (let ((to (current-buffer)))
          (should (tsuki-include-fixer--insert-line from to))
          (should (equal (buffer-string) "aa\nab\nac\nad\n")))))
    (should (equal (buffer-string) "aa\nab\nac\nad\n"))))

(ert-deftest tsuki-include-fixer--insert-line-diff-on-empty-line ()
  "Unit test for `tsuki-include-fixer--insert-line'."
  (with-temp-buffer
    (insert "aa\nab\n\nac\nad\n")
    (let ((from (current-buffer)))
      (with-temp-buffer
        (insert "aa\n\nac\nad\n")
        (let ((to (current-buffer)))
          (should (tsuki-include-fixer--insert-line from to))
          (should (equal (buffer-string) "aa\nab\n\nac\nad\n")))))
    (should (equal (buffer-string) "aa\nab\n\nac\nad\n"))))

(ert-deftest tsuki-include-fixer--symbol-at-point ()
  "Unit test for `tsuki-include-fixer--symbol-at-point'."
  (with-temp-buffer
    (insert "a+bbb::cc")
    (c++-mode)
    (goto-char (point-min))
    (should (equal (tsuki-include-fixer--symbol-at-point) "a"))
    (forward-char)
    ;; Emacs treats the character immediately following a symbol as part of the
    ;; symbol.
    (should (equal (tsuki-include-fixer--symbol-at-point) "a"))
    (forward-char)
    (should (equal (tsuki-include-fixer--symbol-at-point) "bbb::cc"))
    (goto-char (point-max))
    (should (equal (tsuki-include-fixer--symbol-at-point) "bbb::cc"))))

(ert-deftest tsuki-include-fixer--highlight ()
  (with-temp-buffer
    (insert "util::Status foo;\n")
    (setq buffer-file-coding-system 'utf-8-unix)
    (should (equal nil (tsuki-include-fixer--highlight
                        '((Range . ((Offset . 0) (Length . 0)))))))
    (let ((overlay (tsuki-include-fixer--highlight
                    '((Range . ((Offset . 1) (Length . 12)))))))
      (should (equal 2 (overlay-start overlay)))
      (should (equal 14 (overlay-end overlay))))))

;;; tsuki-include-fixer-test.el ends here
