package trees

import (
	"fmt"
	str "strings"
)

func helper(p *int) error {
	*p++ // one more
	fmt.Println("p is", *p)
	return nil
}

func run(p *int) error {
	if p == nil {
		fmt.Printf("no p\n")
	}
	if err := helper(p); err != nil {
		return err
	}
	err := helper(p)
	if err != nil { return err }
	return helper(p)
}
